import os


def f():
    return [{"v": "HOME" in os.environ or "PATH" in os.environ or "USER" in os.environ}]
