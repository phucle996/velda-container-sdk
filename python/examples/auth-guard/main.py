import velda
from velda import Action, Request


@velda.script
def handle(req: Request) -> Action:
    expected = req.env("API_KEY", "demo-key")
    if req.header("x-api-key") == expected:
        req.set_header("x-auth-verified", "1")
        return Action.cont()
    return Action.reject(401, "missing or invalid x-api-key")
