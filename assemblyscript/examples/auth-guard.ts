import { ACTION_CONTINUE, Request, arenaLen, arenaPtr, resetScratch } from "../sdk/velda";

export function velda_arena_ptr(): i32 { return arenaPtr(); }
export function velda_arena_len(): i32 { return arenaLen(); }

export function velda_handle(ctxPtr: i32): i32 {
  resetScratch();
  const req = new Request(ctxPtr as usize);
  const envKey = req.env("API_KEY");
  const expected = envKey !== null ? envKey : "demo-key";
  const got = req.header("x-api-key");
  if (got !== null && got == expected) {
    req.setHeader("x-auth-verified", "1");
    return ACTION_CONTINUE;
  }
  return req.reject(401, "missing or invalid x-api-key");
}
