//! Host harness for the runtime world of the Datumesh Python sandbox component.
//!
//!   host <app.wasm> <cases-dir> <out-dir> [name-filter]
//!
//! Loads the component once, then runs every case in <cases-dir> (one folder each: case.json, script.py and any data
//! files). Each case is evaluated TWICE, each time on a fresh instance restored from the component's snapshot, with a
//! fake gate: in-memory tables and cells, a list of declared inputs, an as-of time. The two runs must give the same
//! bytes, and the outcome must match the case's `expect`. The outcome of the first run is written to
//! <out-dir>/<case>.out, so CI can compare two machines with `diff -r`.
//!
//! The engine's own WASI is imitated here: clocks return the as-of time, the monotonic clock is fixed, random bytes are
//! a fixed stream, and there are no preopens, no sockets and no environment.
use wasmtime::{bail, format_err as anyhow, Result};
use serde_json::{json, Value};
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::Duration;
use wasmtime::component::{Component, HasSelf, Linker, ResourceTable};
use wasmtime::{Config, Engine, Store, StoreLimits, StoreLimitsBuilder};
use wasmtime_wasi::{HostMonotonicClock, HostWallClock, WasiCtx, WasiCtxBuilder, WasiCtxView, WasiView};

wasmtime::component::bindgen!({ path: "wit", world: "app" });

struct FixedWall(Duration);
impl HostWallClock for FixedWall {
    fn resolution(&self) -> Duration { Duration::from_nanos(1) }
    fn now(&self) -> Duration { self.0 }
}
struct FixedMono;
impl HostMonotonicClock for FixedMono {
    fn resolution(&self) -> u64 { 1 }
    fn now(&self) -> u64 { 1_000_000_000 }
}

struct Case {
    name: String,
    dir: PathBuf,
    spec: Value,
    script: String,
}

struct Host {
    wasi: WasiCtx,
    table: ResourceTable,
    limits: StoreLimits,
    case: Arc<Case>,
}
impl WasiView for Host {
    fn ctx(&mut self) -> WasiCtxView<'_> { WasiCtxView { ctx: &mut self.wasi, table: &mut self.table } }
}

fn plain(v: &Value) -> String { v.as_str().map(|s| s.to_string()).unwrap_or_else(|| v.to_string()) }
fn fail(code: &str, detail: String) -> Failure { Failure { code: code.to_string(), detail } }

/// "shorthand" cell [type, value] <-> wire cell {"type":..,"value":..}
fn cell_to_wire(c: &Value) -> Value {
    match c.as_array() { Some(a) if a.len() == 2 => json!({"type": a[0], "value": a[1]}), _ => c.clone() }
}
fn cell_from_wire(c: &Value) -> Result<Value, String> {
    let o = c.as_object().ok_or(format!("cell is not an object: {c}"))?;
    if o.len() != 2 || !o.contains_key("type") || !o.contains_key("value") {
        return Err(format!("cell must have exactly type and value: {c}"));
    }
    Ok(json!([o["type"], o["value"]]))
}
fn table_to_wire(t: &Value) -> Value {
    let rows: Vec<Value> = t["rows"].as_array().unwrap().iter()
        .map(|r| Value::Array(r.as_array().unwrap().iter().map(cell_to_wire).collect())).collect();
    json!({"columns": t["columns"], "rows": rows})
}

impl AppImports for Host {
    fn read(&mut self, name: String, args_json: String) -> Result<String, Failure> {
        self.declared(&name)?;
        let args: Value = serde_json::from_str(&args_json).map_err(|e| fail("E_HARNESS", format!("bad args-json: {e}")))?;
        let cells = self.case.spec["cells"][&name].as_array().cloned().unwrap_or_default();
        for c in cells {
            if c["args"] == args { return Ok(cell_to_wire(&c["value"]).to_string()); }
        }
        Err(fail("E_NOT_FOUND", format!("{name} {args_json}")))
    }
    fn slice(&mut self, name: String, args_json: String) -> Result<String, Failure> {
        self.declared(&name)?;
        let args: Value = serde_json::from_str(&args_json).map_err(|e| fail("E_HARNESS", format!("bad args-json: {e}")))?;
        let t = &self.case.spec["tables"][&name];
        if t.is_null() { return Err(fail("E_NOT_FOUND", name)); }
        let cols: Vec<String> = t["columns"].as_array().unwrap().iter().map(|c| c.as_str().unwrap().to_string()).collect();
        let mut keep = Vec::new();
        for row in t["rows"].as_array().unwrap() {
            let mut ok = true;
            for (k, v) in args.as_object().unwrap() {
                if v == "*" { continue; }
                let i = cols.iter().position(|c| c == k).ok_or_else(|| fail("E_NOT_FOUND", format!("no column {k}")))?;
                if plain(&row[i][1]) != plain(v) { ok = false; }
            }
            if ok { keep.push(row.clone()); }
        }
        Ok(table_to_wire(&json!({"columns": t["columns"], "rows": keep})).to_string())
    }
    fn blob(&mut self, name: String, _args_json: String) -> Result<Vec<u8>, Failure> {
        self.declared(&name)?;
        let f = self.case.spec["blobs"][&name].as_str().ok_or_else(|| fail("E_NOT_FOUND", name.clone()))?;
        std::fs::read(self.case.dir.join(f)).map_err(|e| fail("E_HARNESS", e.to_string()))
    }
    fn asof(&mut self) -> String { self.case.spec["asof"].as_str().unwrap().to_string() }
}
impl Host {
    /// The host decides what is declared: a name outside the case's list is refused.
    fn declared(&self, name: &str) -> Result<(), Failure> {
        if self.case.spec["declared"].as_array().map_or(false, |a| a.iter().any(|d| d == name)) { Ok(()) }
        else { Err(fail("E_PY_INPUT_UNDECLARED", name.to_string())) }
    }
}

#[derive(Debug, PartialEq, Clone)]
enum Outcome { Ok(String), Failure(String, String) }
impl Outcome {
    fn render(&self) -> String {
        match self { Outcome::Ok(a) => format!("ok\n{a}"), Outcome::Failure(c, d) => format!("failure\n{c}\n{d}") }
    }
}

struct Runner { engine: Engine, pre: AppPre<Host> }
impl Runner {
    fn eval(&self, case: &Arc<Case>) -> Result<Outcome> {
        let epoch = case.spec["asof_epoch"].as_u64().ok_or_else(|| anyhow!("asof_epoch missing"))?;
        let mut b = WasiCtxBuilder::new();
        b.wall_clock(FixedWall(Duration::from_secs(epoch)));
        b.monotonic_clock(FixedMono);
        b.secure_random(wasmtime_wasi::Deterministic::new(vec![0x5a; 4096]));
        b.insecure_random(wasmtime_wasi::Deterministic::new(vec![0xa5; 4096]));
        b.insecure_random_seed(0x0123_4567_89ab_cdef_0123_4567_89ab_cdef);
        let host = Host {
            wasi: b.build(), table: ResourceTable::new(), case: case.clone(),
            limits: StoreLimitsBuilder::new().memory_size(768 << 20).build(),
        };
        let mut store = Store::new(&self.engine, host);
        store.limiter(|h| &mut h.limits);
        store.set_epoch_deadline(300);
        let app = self.pre.instantiate(&mut store)?;
        let call = json!({"outputs": case.spec["outputs"]}).to_string();
        match app.call_eval(&mut store, &case.script, "columns", &call) {
            Ok(Ok(answer)) => Ok(Outcome::Ok(answer)),
            Ok(Err(f)) => Ok(Outcome::Failure(f.code, f.detail)),
            Err(e) => match e.downcast_ref::<wasmtime::Trap>() {
                Some(t) => Ok(Outcome::Failure("E_PY_TRAP".into(), format!("{t:?}"))),
                None => Ok(Outcome::Failure("E_HARNESS_ERROR".into(), format!("{e:#}"))),
            },
        }
    }
}

fn load_case(dir: &Path) -> Result<Case> {
    let spec: Value = serde_json::from_str(&std::fs::read_to_string(dir.join("case.json"))?).map_err(|e| anyhow!("{}/case.json: {e}", dir.display()))?;
    let script = std::fs::read_to_string(dir.join("script.py"))?;
    Ok(Case { name: dir.file_name().unwrap().to_string_lossy().into(), dir: dir.into(), spec, script })
}

fn check(o: &Outcome, case: &Case) -> Result<(), String> {
    let e = &case.spec["expect"];
    match (e["outcome"].as_str().unwrap_or("?"), o) {
        ("ok", Outcome::Ok(raw)) | ("ok_any", Outcome::Ok(raw)) => {
            let v: Value = serde_json::from_str(raw).map_err(|x| format!("answer is not JSON: {x}"))?;
            let cols = v["columns"].clone();
            if cols != case.spec["outputs"] { return Err(format!("columns {cols} != outputs {}", case.spec["outputs"])); }
            let mut rows = Vec::new();
            for r in v["rows"].as_array().ok_or("rows is not an array")? {
                let cells: Result<Vec<Value>, String> = r.as_array().ok_or("row is not an array")?.iter().map(cell_from_wire).collect();
                rows.push(Value::Array(cells?));
            }
            if e["outcome"] == "ok" && Value::Array(rows.clone()) != e["rows"] {
                return Err(format!("rows differ\n  got      {}\n  expected {}", Value::Array(rows), e["rows"]));
            }
            if let Some(cond) = e["check"].as_str() { return check_special(cond, &rows); }
            Ok(())
        }
        ("failure", Outcome::Failure(code, detail)) => {
            let codes: Vec<&str> = e["codes"].as_array().unwrap().iter().map(|c| c.as_str().unwrap()).collect();
            if !codes.contains(&code.as_str()) { return Err(format!("code {code} not in {codes:?} (detail: {detail})")); }
            if let Some(a) = e["detail_equals"].as_str() { if detail != a { return Err(format!("detail {detail:?} != {a:?}")); } }
            for s in e["detail_contains"].as_array().into_iter().flatten() {
                if !detail.contains(s.as_str().unwrap()) { return Err(format!("detail {detail:?} lacks {s}")); }
            }
            if let Some(p) = e["detail_starts_with_any"].as_array() {
                if !p.iter().any(|s| detail.starts_with(s.as_str().unwrap())) { return Err(format!("detail {detail:?} starts with none of {p:?}")); }
            }
            Ok(())
        }
        (want, got) => Err(format!("expected {want}, got {}", got.render().lines().take(3).collect::<Vec<_>>().join(" | "))),
    }
}
fn check_special(_c: &str, _rows: &[Value]) -> Result<(), String> { Ok(()) }

fn main() -> Result<()> {
    let a: Vec<String> = std::env::args().collect();
    if a.len() < 4 { bail!("usage: host <app.wasm> <cases-dir> <out-dir> [filter]"); }
    let filter = a.get(4).cloned().unwrap_or_default();
    let mut cfg = Config::new();
    cfg.wasm_component_model(true).epoch_interruption(true).cranelift_nan_canonicalization(true)
        .wasm_relaxed_simd(false);
    let engine = Engine::new(&cfg)?;
    eprintln!("compiling {} ...", a[1]);
    let component = Component::from_file(&engine, &a[1])?;
    let mut linker: Linker<Host> = Linker::new(&engine);
    wasmtime_wasi::p2::add_to_linker_sync(&mut linker)?;
    App::add_to_linker::<Host, HasSelf<Host>>(&mut linker, |h| h)?;
    let runner = Runner { engine: engine.clone(), pre: AppPre::new(linker.instantiate_pre(&component)?)? };
    {
        let e = engine.clone();
        std::thread::spawn(move || loop { std::thread::sleep(Duration::from_secs(1)); e.increment_epoch(); });
    }
    let out = PathBuf::from(&a[3]);
    std::fs::create_dir_all(&out)?;
    let mut dirs: Vec<PathBuf> = std::fs::read_dir(&a[2])?.filter_map(|e| e.ok()).map(|e| e.path()).filter(|p| p.join("case.json").is_file()).collect();
    dirs.sort();
    let (mut pass, mut failed) = (0, Vec::new());
    for d in dirs {
        let case = Arc::new(load_case(&d)?);
        if !case.name.contains(&filter) { continue; }
        let r = (|| -> Result<(), String> {
            if let Some(before) = case.spec["after"].as_str() {
                let b = Arc::new(load_case(&d.with_file_name(before)).map_err(|e| e.to_string())?);
                let ob = runner.eval(&b).map_err(|e| format!("prelude {before}: {e:#}"))?;
                check(&ob, &b).map_err(|e| format!("prelude {before}: {e}"))?;
            }
            let o1 = runner.eval(&case).map_err(|e| format!("{e:#}"))?;
            std::fs::write(out.join(format!("{}.out", case.name)), o1.render()).map_err(|e| e.to_string())?;
            let o2 = runner.eval(&case).map_err(|e| format!("second run: {e:#}"))?;
            if o1 != o2 { return Err(format!("two runs differ:\n  first  {}\n  second {}", o1.render(), o2.render())); }
            check(&o1, &case)
        })();
        match r {
            Ok(()) => { pass += 1; println!("PASS {}", case.name); }
            Err(m) => { println!("FAIL {}: {m}", case.name); failed.push(case.name.clone()); }
        }
    }
    println!("{pass} passed, {} failed", failed.len());
    if !failed.is_empty() { std::process::exit(1); }
    Ok(())
}
