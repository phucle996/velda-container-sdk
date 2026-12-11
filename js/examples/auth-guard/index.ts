import { Action, defineScript } from "@velda/sdk";

defineScript((req) => {
  const expected = req.env("API_KEY") ?? "demo-key";
  if (req.header("x-api-key") === expected) {
    req.setHeader("x-auth-verified", "1");
    return Action.continue();
  }
  return Action.reject(401, "missing or invalid x-api-key");
});
