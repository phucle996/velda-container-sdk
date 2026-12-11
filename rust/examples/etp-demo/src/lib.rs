use serde::Serialize;
use velda_sdk::{HttpFaas, Request, Response, Result, connect, container};

#[derive(Serialize)]
struct DemoReply<'a> {
    sdk: &'static str,
    etp_id: &'static str,
    upstream_status: u16,
    upstream_body: &'a str,
    path: &'a str,
}

#[container]
fn handle(req: Request) -> Result<Response> {
    let faas = connect::<HttpFaas>("echo-faas")?;
    let reply = faas
        .post("/sdk-echo")
        .header("x-velda-sdk", "rust-0.1")
        .body(b"hello from velda-sdk".to_vec())
        .send()?;

    let upstream_body = reply.text().unwrap_or("");
    velda_sdk::log!(
        "etp-demo invoked echo-faas status={} bytes={}",
        reply.status,
        reply.body.len()
    );

    Ok(Response::json(
        200,
        &DemoReply {
            sdk: "velda-sdk-rust",
            etp_id: "echo-faas",
            upstream_status: reply.status,
            upstream_body,
            path: req.path(),
        },
    ))
}
