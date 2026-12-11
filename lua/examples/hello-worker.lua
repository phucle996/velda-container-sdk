velda.handle(function(req)
  local mode = req:env("APP_MODE", "default")
  velda.log("lua-hello method=" .. req:method() .. " path=" .. req:path() .. " mode=" .. mode)
  local json = '{"runtime":"velda-sdk-lua","method":"' .. req:method()
    .. '","path":"' .. req:path()
    .. '","client_ip":"' .. req:client_ip()
    .. '","mode":"' .. mode .. '"}'
  return velda.ok(json)
end)
