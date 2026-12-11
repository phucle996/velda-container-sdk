import { Response, defineContainer, log } from "@velda/sdk";

defineContainer((req) => {
  const mode = req.env("APP_MODE") ?? "default";
  log(`js-hello method=${req.method} path=${req.path} mode=${mode}`);
  return Response.json(200, {
    runtime: "velda-sdk-js",
    method: req.method,
    path: req.path,
    client_ip: req.clientIp,
    mode,
  });
});
