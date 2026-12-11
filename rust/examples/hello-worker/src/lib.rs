use serde::Serialize;
use velda_sdk::{Request, Response, container};

#[derive(Serialize)]
struct HelloPayload<'a> {
    runtime: &'static str,
    method: &'static str,
    path: &'a str,
    client_ip: &'a str,
    mode: &'a str,
}

#[container]
fn handle(req: Request) -> Response {
    let mode = req.env("APP_MODE").unwrap_or("default");
    velda_sdk::log!(
        "hello-worker method={} path={} mode={}",
        req.method().as_str(),
        req.path(),
        mode
    );
    Response::json(
        200,
        &HelloPayload {
            runtime: "velda-sdk-rust",
            method: req.method().as_str(),
            path: req.path(),
            client_ip: req.client_ip(),
            mode,
        },
    )
}
