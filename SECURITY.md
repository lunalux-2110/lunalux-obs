# Security

## Reporting a problem

Report it privately, through GitHub: on this repository, open **Security → Report a vulnerability**.
Please do not open a public issue for it.

## What the plugin exposes

The plugin opens no listening port of its own.

- The **source** joins the multicast group it is told to, on the interface you choose.
- The **output** sends to the destination you set.
- Both register with this machine's LunaLux engine over **loopback only**.
  The engine then advertises them on NMOS (IS-04, IS-05), which has no authentication.
  A controller on the network can route to the source, and start or stop the output.
  An output you started yourself is never stopped by a controller.

ST 2110 multicast carries no authentication. Run it on a closed media network.

The engine's network door, and the site token that guards it, are described in the engine's
[SECURITY.md](https://github.com/lunalux-2110/lunalux-engine/blob/main/SECURITY.md).

## Supported versions

Before 1.0, only the latest release is supported.
