# What goes on the SD card

Format the card as FAT32 (32GB). Copy `config.example.json` to the top of the
card, rename it `config.json`, and fill in your Wi-Fi and server details.

Optional: `ca.pem`, the root certificate for `server_url` when it is `https://`.

The firmware makes these itself on first start:

```
/recording/   file currently being written
/outbox/      finished, not yet confirmed by the server
/trash/       confirmed by the server, deleted after 24 hours
/reminders.json
/log.txt
```
