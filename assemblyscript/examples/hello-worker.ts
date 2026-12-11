import { Request, arenaLen, arenaPtr, resetScratch } from "../sdk/velda";

export function velda_arena_ptr(): i32 { return arenaPtr(); }
export function velda_arena_len(): i32 { return arenaLen(); }

export function velda_handle(ctxPtr: i32): i32 {
  resetScratch();
  const req = new Request(ctxPtr as usize);
  const modeVal = req.env("APP_MODE");
  const mode = modeVal !== null ? modeVal : "default";
  req.log("as-hello method=" + req.method + " path=" + req.path + " mode=" + mode);
  return req.respond(
    200,
    '{"runtime":"velda-sdk-assemblyscript","method":"' +
      req.method +
      '","path":"' +
      req.path +
      '","client_ip":"' +
      req.clientIp +
      '","mode":"' +
      mode +
      '"}',
  );
}
