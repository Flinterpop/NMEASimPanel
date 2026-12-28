/*
 * nmeagen -- a GPS NMEA-0183 talker on a PC COM port, timed by the PC's UTC clock.
 *
 * The panel's sentences (nmea_sim.cpp, the same builders) sent from a PC instead:
 * each second's RMC / GGA / VTG / GLL leave as that UTC second begins, and carry
 * that second. A consumer that treats the sentence time as true time (a host that
 * time-tags navigation data with it, say) then gets a time as good as the PC's
 * clock, which the free-running panel cannot give.
 *
 * It writes to one end of a COM port pair (a virtual null-modem pair, or two
 * adapters wired back to back); the application under test opens the other end.
 *
 *   nmeagen COM1
 *   nmeagen COM1 baud=9600 lat=44.65 lon=-63.57 alt=300 speed=150 heading=90 turn=1
 *   nmeagen COM1 offset=-0.7 for=600
 *
 * Runs until Ctrl+C, or for the seconds given by for=. Exit code 0 = stopped as
 * asked, 1 = bad arguments, 2 = the port failed.
 */
#include "../nmea_sim.h"

#include <windows.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

struct Options {
  const char *port = nullptr;
  int    baud = 9600;
  double offset_sec = 0.0;      /* added to the PC's UTC before it is used */
  long   run_sec = 0;           /* 0 = until Ctrl+C */
  bool   have_lat = false, have_lon = false, have_alt = false;
  bool   have_speed = false, have_heading = false, have_turn = false;
  double lat = 0.0, lon = 0.0, alt = 0.0, speed = 0.0, heading = 0.0, turn = 0.0;
};

const long kMaxRunSec = 7L * 24L * 3600L;   /* the loop's bound: a week */

volatile LONG g_stop = 0;

BOOL WINAPI on_ctrl(DWORD type) {
  if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
    InterlockedExchange(&g_stop, 1);
    return TRUE;
  }
  return FALSE;
}

void usage(void) {
  printf("nmeagen - GPS NMEA-0183 on a COM port, timed by this PC's UTC clock\n\n"
         "  nmeagen COMx [key=value ...]\n\n"
         "  baud=9600      4800 to 115200\n"
         "  lat= lon=      start position, decimal degrees (north and east positive)\n"
         "  alt=           altitude, metres MSL\n"
         "  speed=         knots\n"
         "  heading=       course over ground, degrees true\n"
         "  turn=          degrees per second (0 = a straight line)\n"
         "  offset=        seconds added to the PC's UTC (may be negative or fractional)\n"
         "  for=           stop after this many seconds (default: run until Ctrl+C)\n");
}

/* One number with nothing after it, inside [lo, hi]. */
bool number_in(const char *text, double lo, double hi, double *out) {
  assert(text != nullptr && out != nullptr);
  char *end = nullptr;
  const double v = strtod(text, &end);
  if (end == text || *end != '\0' || !(v >= lo && v <= hi)) { return false; }
  *out = v;
  return true;
}

/* One key=value argument. Returns false, naming it, when it is not understood. */
bool parse_pair(const char *arg, Options *o) {
  assert(arg != nullptr && o != nullptr);
  const char *eq = strchr(arg, '=');
  double v = 0.0;
  bool ok = false;
  if (eq != nullptr) {
    const size_t n = (size_t)(eq - arg);
    const char *val = eq + 1;
    if (n == 4 && strncmp(arg, "baud", n) == 0) { ok = number_in(val, 4800, 115200, &v); o->baud = (int)v; }
    else if (n == 3 && strncmp(arg, "lat", n) == 0) { ok = number_in(val, -90, 90, &o->lat); o->have_lat = ok; }
    else if (n == 3 && strncmp(arg, "lon", n) == 0) { ok = number_in(val, -180, 180, &o->lon); o->have_lon = ok; }
    else if (n == 3 && strncmp(arg, "alt", n) == 0) { ok = number_in(val, -1000, 100000, &o->alt); o->have_alt = ok; }
    else if (n == 5 && strncmp(arg, "speed", n) == 0) { ok = number_in(val, 0, 5000, &o->speed); o->have_speed = ok; }
    else if (n == 7 && strncmp(arg, "heading", n) == 0) { ok = number_in(val, 0, 360, &o->heading); o->have_heading = ok; }
    else if (n == 4 && strncmp(arg, "turn", n) == 0) { ok = number_in(val, -90, 90, &o->turn); o->have_turn = ok; }
    else if (n == 6 && strncmp(arg, "offset", n) == 0) { ok = number_in(val, -86400, 86400, &o->offset_sec); }
    else if (n == 3 && strncmp(arg, "for", n) == 0) { ok = number_in(val, 1, (double)kMaxRunSec, &v); o->run_sec = (long)v; }
  }
  if (!ok) { fprintf(stderr, "nmeagen: not understood, or out of range: %s\n", arg); }
  return ok;
}

bool parse_args(int argc, char **argv, Options *o) {
  assert(argv != nullptr && o != nullptr);
  if (argc < 2 || _strnicmp(argv[1], "COM", 3) != 0 || atoi(argv[1] + 3) < 1) { return false; }
  o->port = argv[1];
  const int kMaxArgs = 16;
  if (argc > kMaxArgs) { return false; }
  for (int i = 2; i < argc; i++) {
    if (!parse_pair(argv[i], o)) { return false; }
  }
  return true;
}

void apply(const Options &o, NmeaSim *s) {
  assert(s != nullptr);
  nmea_sim_defaults(s);
  if (o.have_lat)     { s->lat_deg = o.lat; }
  if (o.have_lon)     { s->lon_deg = o.lon; }
  if (o.have_alt)     { s->alt_m = (float)o.alt; }
  if (o.have_speed)   { s->speed_kn = (float)o.speed; }
  if (o.have_heading) { s->heading_deg = (o.heading >= 360.0) ? 0.0f : (float)o.heading; }
  if (o.have_turn)    { s->turn_rate_dps = (float)o.turn; }
  assert(s->lat_deg >= -90.0 && s->lat_deg <= 90.0);
}

/* 8N1, no flow control, and a write that gives up instead of hanging when the
 * other end is not being read. Returns INVALID_HANDLE_VALUE, having said why. */
HANDLE open_port(const char *port, int baud) {
  assert(port != nullptr && baud > 0);
  char path[32];
  snprintf(path, sizeof(path), "\\\\.\\%s", port);   /* this form works past COM9 */
  HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    fprintf(stderr, "nmeagen: cannot open %s (error %lu)\n", port, GetLastError());
    return h;
  }
  DCB dcb;
  ZeroMemory(&dcb, sizeof(dcb));
  dcb.DCBlength = sizeof(dcb);
  COMMTIMEOUTS to;
  ZeroMemory(&to, sizeof(to));
  to.WriteTotalTimeoutConstant = 500;
  bool ok = GetCommState(h, &dcb) != 0;
  dcb.BaudRate = (DWORD)baud;
  dcb.ByteSize = 8;
  dcb.Parity = NOPARITY;
  dcb.StopBits = ONESTOPBIT;
  dcb.fBinary = TRUE;
  dcb.fOutxCtsFlow = FALSE;
  dcb.fOutxDsrFlow = FALSE;
  dcb.fDtrControl = DTR_CONTROL_ENABLE;
  dcb.fRtsControl = RTS_CONTROL_ENABLE;
  dcb.fOutX = FALSE;
  dcb.fInX = FALSE;
  ok = ok && SetCommState(h, &dcb) != 0 && SetCommTimeouts(h, &to) != 0;
  if (!ok) {
    fprintf(stderr, "nmeagen: cannot configure %s at %d baud (error %lu)\n", port, baud, GetLastError());
    (void)CloseHandle(h);
    return INVALID_HANDLE_VALUE;
  }
  return h;
}

/* The clock everything is timed by: the PC's UTC plus the offset, in microseconds
 * since 1970. */
long long clock_us(double offset_sec) {
  FILETIME ft;
  GetSystemTimePreciseAsFileTime(&ft);
  const unsigned long long t = ((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
  const long long kEpoch1601To1970 = 116444736000000000LL;   /* in 100 ns units */
  const long long us = ((long long)t - kEpoch1601To1970) / 10;
  assert(us > 0);
  return us + (long long)(offset_sec * 1e6);
}

/* Sleep until the clock passes the start of second 'target' (or a stop is asked).
 * Sleeps most of the way, then in 1 ms steps; bounded at 2000 steps. */
void wait_for_second(long long target_sec, double offset_sec) {
  const long long target_us = target_sec * 1000000LL;
  const int kMaxSteps = 2000;
  for (int i = 0; i < kMaxSteps && g_stop == 0; i++) {
    const long long left = target_us - clock_us(offset_sec);
    if (left <= 0) { return; }
    Sleep(left > 20000 ? (DWORD)((left - 15000) / 1000) : 1);
  }
}

/* One second's sentences, each ended CR LF. False when the port did not take them. */
bool send_second(HANDLE h, NmeaSim *s) {
  assert(h != INVALID_HANDLE_VALUE && s != nullptr);
  static char lines[8][NMEA_LINE_MAX];
  char out[8 * (NMEA_LINE_MAX + 2)];
  const int n = nmea_sim_build_all(s, lines, 8);
  size_t len = 0;
  for (int i = 0; i < n; i++) {
    const int w = snprintf(out + len, sizeof(out) - len, "%s\r\n", lines[i]);
    if (w < 0 || (size_t)w >= sizeof(out) - len) { return false; }
    len += (size_t)w;
  }
  DWORD wrote = 0;
  if (!WriteFile(h, out, (DWORD)len, &wrote, nullptr) || wrote != (DWORD)len) {
    fprintf(stderr, "\nnmeagen: the port took %lu of %lu bytes (error %lu): is the other end open?\n",
            wrote, (unsigned long)len, GetLastError());
    return false;
  }
  s->sentence_count += (uint32_t)n;
  return true;
}

int run(const Options &o, HANDLE h) {
  NmeaSim sim;
  apply(o, &sim);
  timeBeginPeriod(1);   /* 1 ms sleeps, so a second is met within a millisecond or two */
  long long sec = clock_us(o.offset_sec) / 1000000LL + 1;
  const long limit = (o.run_sec > 0) ? o.run_sec : kMaxRunSec;
  int rc = 0;
  for (long n = 0; n < limit && g_stop == 0; n++) {
    wait_for_second(sec, o.offset_sec);
    if (g_stop != 0) { break; }
    /* A PC that slept, or a clock that was stepped: carry on from now, moving
     * the position by the seconds really gone (at most ten). */
    const long long now_sec = clock_us(o.offset_sec) / 1000000LL;
    long long gone = now_sec - (sec - 1);
    if (gone < 1) { gone = 1; }
    if (gone > 10) { gone = 10; }
    sec = (now_sec > sec) ? now_sec : sec;
    if (n > 0) { nmea_sim_move(&sim, (float)gone); }
    if (!nmea_sim_set_utc(&sim, sec)) {
      fprintf(stderr, "\nnmeagen: the clock reads outside 2000 to 2099\n");
      rc = 2;
      break;
    }
    if (!send_second(h, &sim)) { rc = 2; break; }
    printf("\r%04u-%02u-%02u %02u:%02u:%02u UTC  %.5f, %.5f  %.1f kn  %05.1f deg  sent %lu ",
           sim.year, sim.month, sim.day, sim.hour, sim.minute, sim.second, sim.lat_deg, sim.lon_deg,
           (double)sim.speed_kn, (double)sim.heading_deg, (unsigned long)sim.sentence_count);
    fflush(stdout);
    sec++;
  }
  timeEndPeriod(1);
  printf("\n");
  return rc;
}

}  // namespace

int main(int argc, char **argv) {
  Options o;
  if (!parse_args(argc, argv, &o)) {
    usage();
    return 1;
  }
  if (!SetConsoleCtrlHandler(on_ctrl, TRUE)) {
    fprintf(stderr, "nmeagen: Ctrl+C cannot be caught here; use for= to stop\n");
  }
  HANDLE h = open_port(o.port, o.baud);
  if (h == INVALID_HANDLE_VALUE) { return 2; }
  printf("nmeagen: %s at %d baud, RMC GGA VTG GLL each UTC second", o.port, o.baud);
  if (o.offset_sec != 0.0) { printf(" (PC clock %+.3f s)", o.offset_sec); }
  printf(". Ctrl+C stops.\n");
  const int rc = run(o, h);
  (void)CloseHandle(h);
  return rc;
}
