import { Request, VERB_HTTP_POST, arenaLen, arenaPtr, resetScratch } from "../sdk/velda";

export function velda_arena_ptr(): i32 { return arenaPtr(); }
export function velda_arena_len(): i32 { return arenaLen(); }

export function velda_handle(ctxPtr: i32): i32 {
  resetScratch();
  const req = new Request(ctxPtr as usize);
  const faas = req.connectHttpFaas("echo-faas");
  if (faas.err != 0) {
    return req.respond(500, '{"error":"etp echo-faas not bound"}');
  }
  const reply = faas.invoke(VERB_HTTP_POST, "/as-sdk-echo", "hello from velda-sdk-assemblyscript");
  if (reply.hostErr != 0) {
    return req.respond(502, '{"error":"etp call failed"}');
  }
  return req.respond(reply.status, reply.body);
}
