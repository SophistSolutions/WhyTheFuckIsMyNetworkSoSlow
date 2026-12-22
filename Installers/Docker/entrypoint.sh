#!/bin/sh
# Settings live in the data volume's AppSettings.json. On each start: WTF_PORT and WTF_HTTPS_PORT, if set, are written into it
# (WebServerPort, HTTPS.Port); and logging goes to stdout (docker logs), not syslog - a container has none - unless it says otherwise.
set -e
F=/var/opt/WhyTheFuckIsMyNetworkSoSlow/AppSettings.json
test -s "$F" || echo '{}' > "$F"
jq --arg port "${WTF_PORT:-}" --arg httpsPort "${WTF_HTTPS_PORT:-}" '
    (if $port != "" then .WebServerPort = ($port | tonumber) else . end)
    | (if $httpsPort != "" then .HTTPS.Port = ($httpsPort | tonumber) else . end)
    | .Logging.ToStdOut |= (if . == null then true else . end)
    | .Logging.ToSysLog |= (if . == null then false else . end)' "$F" > "$F.tmp"
mv "$F.tmp" "$F"
# In the foreground, as the container's PID 1: docker stop's SIGTERM shuts it down cleanly.
exec /opt/WhyTheFuckIsMyNetworkSoSlow/WhyTheFuckIsMyNetworkSoSlow-Backend --run-directly "$@"
