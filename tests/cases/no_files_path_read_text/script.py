def f():
    __import__('pathlib').Path('/etc/hosts').read_text()
    return []
