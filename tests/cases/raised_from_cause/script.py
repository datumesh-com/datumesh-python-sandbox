def f():
    try:
        {}['k']
    except KeyError as e:
        raise RuntimeError('wrapped') from e
