import { Response, connectHttpFaas, defineContainer, log } from "@velda/sdk";

defineContainer((req) => {
  const faas = connectHttpFaas("echo-faas");
  const reply = faas
    .post("/js-sdk-echo")
    .header("x-velda-sdk", "js-0.1")
    .body("hello from velda-sdk-js")
    .send();

  log(`js-etp-demo status=${reply.status} bytes=${reply.body.length}`);
  return Response.json(200, {
    sdk: "velda-sdk-js",
    etp_id: "echo-faas",
    upstream_status: reply.status,
    upstream_body: reply.text(),
    path: req.path,
  });
});
