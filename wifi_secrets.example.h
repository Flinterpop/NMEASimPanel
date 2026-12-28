/* Copy this file to wifi_secrets.h and fill it in. wifi_secrets.h is
 * gitignored: never commit it, this repository is public.
 *
 * With it present the panel takes UTC from a time server over Wi-Fi and
 * sends each second's sentences on the true second. The ESP32 radio is
 * 2.4 GHz only: name a 2.4 GHz network. */
#define WIFI_SSID  "your-network-name"
#define WIFI_PASS  "your-password"

/* Optional: a time server other than pool.ntp.org, for a network with no
 * route to the internet. */
/* #define NTP_SERVER "192.0.2.1" */
