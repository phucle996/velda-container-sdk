use velda_sdk::{Action, Request, script};

#[script(headers = ref_mut, body = none)]
fn handle(mut req: Request) -> Action {
    let expected = req.env("API_KEY").unwrap_or("demo-key");
    match req.header("x-api-key") {
        Some(ref key) if key == expected => {
            req.set_header("x-auth-verified", "1");
            Action::Continue
        }
        _ => Action::reject(401, "missing or invalid x-api-key"),
    }
}
