velda.handle(function(req)
  local expected = req:env("API_KEY", "demo-key")
  if req:header("x-api-key") == expected then
    req:set_header("x-auth-verified", "1")
    return velda.continue()
  end
  return velda.reject(401, "missing or invalid x-api-key")
end)
