# 286BSD browser console

Run this on a modern host with Node.js 22 or later. It opens one Telnet
connection to a fixed 286BSD target per browser session. The page includes
guest login instructions and commands to try.

## Try it with QEMU

Start `make run-server` from the project root. In another terminal, run
the console from its own directory.

```sh
cd web-console
npm ci
npm start
```

Open `http://127.0.0.1:7681`, select **Connect**, and log in as `guest`.
`TELNET_HOST` and `TELNET_PORT` default to `127.0.0.1` and `2323`.
`WEB_PORT` changes the local HTTP port. The service allows three active
sessions by default and closes a session after five minutes without
keyboard input. Set `WEB_SESSIONS` and `WEB_IDLE_SECONDS` to adjust them.

## Serve it over HTTPS

Run the console and a reverse proxy on the same modern host. Set the
console's expected origin and its private Telnet target. Substitute the
dedicated demo hostname and the AT's private address.

```sh
WEB_ORIGIN=https://at.example.org TELNET_HOST=192.0.2.10 TELNET_PORT=23 npm start
```

This Caddy configuration forwards the page, keyboard input, and the
streaming terminal output over HTTPS. Use a dedicated hostname at `/`.

```caddyfile
at.example.org {
    reverse_proxy 127.0.0.1:7681 {
        flush_interval 10ms
    }
}
```

Restrict the 286BSD Telnet listener to the private link between the relay
and the guest. Anyone who can open the demo page can attempt a guest
login, so use a dedicated demo image and put any audience restrictions
on the HTTPS proxy. [Caddy reverse proxy documentation](https://caddyserver.com/docs/caddyfile/directives/reverse_proxy)

The browser terminal uses xterm.js. Its Telnet relay reports `TERM=xterm`
and forwards changes in the browser terminal's dimensions to 286BSD.
[xterm.js documentation](https://xtermjs.org/docs/), [Telnet terminal type](https://www.rfc-editor.org/rfc/rfc1091.html)
