def f():
    __import__('socket').getaddrinfo('example.com', 80)
    return []
