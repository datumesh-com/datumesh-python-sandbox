def f():
    __import__('socket').create_connection(('127.0.0.1', 80), timeout=1)
    return []
