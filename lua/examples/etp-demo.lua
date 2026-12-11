velda.handle(function(req)
  local faas, err = velda.connect_http_faas("echo-faas")
  if not faas then
    return velda.respond(500, '{"error":"' .. err .. '"}')
  end
  local reply, rerr = faas:post("/lua-sdk-echo", "hello from velda-sdk-lua", { { "x-velda-sdk", "lua-0.1" } })
  if not reply then
    return velda.respond(502, '{"error":"' .. rerr .. '"}')
  end
  velda.log("lua-etp-demo status=" .. tostring(reply.status))
  return velda.respond(reply.status, reply.body)
end)
