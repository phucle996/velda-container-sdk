import velda
from velda import Request, Response


@velda.container
def handle(req: Request) -> Response:
    mode = req.env("APP_MODE", "default")
    velda.log(f"py-hello method={req.method} path={req.path} mode={mode}")
    return Response.json(
        200,
        {
            "runtime": "velda-sdk-python",
            "method": req.method,
            "path": req.path,
            "client_ip": req.client_ip,
            "mode": mode,
        },
    )
