import velda
from velda import Request, Response, connect_http_faas


@velda.container
def handle(req: Request) -> Response:
    faas = connect_http_faas("echo-faas")
    reply = (
        faas.post("/py-sdk-echo")
        .header("x-velda-sdk", "py-0.1")
        .body("hello from velda-sdk-python")
        .send()
    )
    velda.log(f"py-etp-demo status={reply.status} bytes={len(reply.body)}")
    return Response.json(
        200,
        {
            "sdk": "velda-sdk-python",
            "etp_id": "echo-faas",
            "upstream_status": reply.status,
            "upstream_body": reply.text(),
            "path": req.path,
        },
    )
