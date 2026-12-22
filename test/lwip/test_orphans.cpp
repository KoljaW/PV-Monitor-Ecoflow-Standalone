// Versuch am PC mit dem Original-lwIP von Espressif: Was behält das Gerät im Speicher, wenn der Browser beim Laden
// verschwindet – ohne und mit tcpDropOrphans()? Und: viele kleine Schreibvorgänge gegen einen großen (Sendepuffer).
// Zeit läuft simuliert, der „Funk“ ist eine Warteschlange, die Pakete verzögert oder verwirft.
#include <lwip/init.h>
#include <lwip/netif.h>
#include <lwip/priv/tcp_priv.h>
#include <lwip/tcp.h>

#include <cstring>
#include <deque>
#include <vector>

#include "../../src/tcp_care.h"

static size_t g_heap = 0;
extern "C" void* host_malloc(size_t n) { size_t* p = (size_t*)malloc(n + 16); p[0] = n; g_heap += n; return p + 2; }
extern "C" void* host_calloc(size_t a, size_t b) { void* p = host_malloc(a * b); memset(p, 0, a * b); return p; }
extern "C" void host_free(void* p) { if (!p) return; size_t* q = (size_t*)p - 2; g_heap -= q[0]; free(q); }

static uint32_t g_ms = 0;
extern "C" u32_t sys_now() { return g_ms; }
extern "C" void tcp_timer_needed() {}
struct Pkt { uint32_t at; std::vector<uint8_t> d; };
static std::deque<Pkt> air;
static bool g_drop = false;
static int g_sent = 0;
static netif nif;
static err_t out(netif*, pbuf* p, const ip4_addr_t*) {
  ++g_sent;
  if (g_drop) return ERR_OK;
  std::vector<uint8_t> d(p->tot_len);
  pbuf_copy_partial(p, d.data(), p->tot_len, 0);
  air.push_back({g_ms + 5, d});
  return ERR_OK;
}
static err_t nifInit(netif* n) { n->output = out; n->mtu = 1500; n->flags = NETIF_FLAG_UP | NETIF_FLAG_LINK_UP; return ERR_OK; }
static void run(uint32_t ms) {
  for (uint32_t i = 0; i < ms; ++i) {
    ++g_ms;
    while (!air.empty() && (int32_t)(g_ms - air.front().at) >= 0) {
      auto d = air.front().d;
      air.pop_front();
      pbuf* p = pbuf_alloc(PBUF_RAW, d.size(), PBUF_RAM);
      pbuf_take(p, d.data(), d.size());
      if (nif.input(p, &nif) != ERR_OK) pbuf_free(p);
    }
    if (g_ms % 250 == 0) tcp_tmr();
  }
}

static tcp_pcb* srvConn = nullptr;
static size_t got = 0;
static uint32_t gotAt = 0;
static err_t onAccept(void*, tcp_pcb* p, err_t) { srvConn = p; ip_set_option(p, SOF_KEEPALIVE); p->keep_idle = 5000; p->keep_intvl = 5000; p->keep_cnt = 3; return ERR_OK; }
static err_t onRecv(void*, tcp_pcb* p, pbuf* b, err_t) { if (b) { got += b->tot_len; gotAt = g_ms; tcp_recved(p, b->tot_len); pbuf_free(b); } return ERR_OK; }
static err_t onConn(void*, tcp_pcb*, err_t) { return ERR_OK; }
static tcp_pcb* connectClient() {
  srvConn = nullptr;
  tcp_pcb* c = tcp_new();
  tcp_recv(c, onRecv);
  tcp_connect(c, &nif.ip_addr, 80, onConn);
  run(50);
  return c;
}

static int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; printf("  FEHLER: %s (Zeile %d)\n", #x, __LINE__); } } while (0)

// n-mal: Seite laden, Funk weg, Server schließt (wie beim Verdrängen der ältesten Verbindung), Browser ist fort
static void orphans(int n, bool care, uint32_t* peak, uint32_t* freeAfterS) {
  size_t base = g_heap;
  *peak = 0;
  for (int k = 0; k < n; ++k) {
    g_drop = false;
    tcp_pcb* c = connectClient();
    g_drop = true;
    static uint8_t page[5760];
    tcp_write(srvConn, page, tcp_sndbuf(srvConn), TCP_WRITE_FLAG_COPY);
    tcp_output(srvConn);
    tcp_recv(srvConn, nullptr);
    tcp_close(srvConn);
    tcp_abort(c);  // Browser-Seite weg, das RST geht im Funkloch verloren
    if (g_heap - base > *peak) *peak = g_heap - base;
    run(500);
  }
  uint32_t t0 = g_ms;
  while (g_ms - t0 < 3600000 && tcpInfo().orphans) {
    run(1000);
    if (care && (g_ms - t0) / 1000 % 5 == 0) tcpDropOrphans(80, 10000);
  }
  *freeAfterS = (g_ms - t0) / 1000;
  g_drop = false;
  run(130000);  // Wartezustände abbauen
  CHECK(g_heap <= base + 64);
}

// Eine Antwort in Teilstücken schreiben; Dauer bis alles beim Browser ist, Zahl der Pakete, Spitze im Speicher
static void response(const std::vector<int>& parts, bool nodelay, const char* name, uint32_t* ms) {
  tcp_pcb* c = connectClient();
  if (nodelay) tcp_nagle_disable(srvConn);
  run(2000);
  // Browser mit verzögerter Bestätigung (lwIP: bis 250 ms, Windows typisch 40–200 ms)
  size_t base = g_heap, peak = 0, total = 0;
  static uint8_t buf[6000];
  got = 0;
  g_sent = 0;
  uint32_t t0 = g_ms;
  for (int p : parts) { tcp_write(srvConn, buf, p, TCP_WRITE_FLAG_COPY); tcp_output(srvConn); total += p; peak = std::max(peak, g_heap - base); }
  while (got < total && g_ms - t0 < 10000) run(1);
  *ms = gotAt - t0;
  printf("  %-34s %4u ms, %2d Pakete, Speicher kurz %5zu B\n", name, *ms, g_sent, peak);
  tcp_close(srvConn);
  tcp_abort(c);
  run(130000);
}

int main() {
  lwip_init();
  ip4_addr_t a, m, g;
  IP4_ADDR(&a, 10, 0, 0, 1);
  IP4_ADDR(&m, 255, 255, 255, 0);
  IP4_ADDR(&g, 10, 0, 0, 1);
  netif_add(&nif, &a, &m, &g, nullptr, nifInit, ip_input);
  netif_set_default(&nif);
  tcp_pcb* l = tcp_new();
  tcp_bind(l, IP_ADDR_ANY, 80);
  l = tcp_listen(l);
  tcp_accept(l, onAccept);

  uint32_t p1, t1, p2, t2;
  printf("4x neu geladen, waehrend der Browser nicht erreichbar ist:\n");
  orphans(4, false, &p1, &t1);
  printf("  ohne Aufraeumen: %5u B belegt, frei nach %4u s\n", p1, t1);
  orphans(4, true, &p2, &t2);
  printf("  mit Aufraeumen:  %5u B belegt, frei nach %4u s\n", p2, t2);
  CHECK(t1 > 120);
  CHECK(t2 <= 20);

  // Offene, gesunde Verbindung darf nie abgebrochen werden
  tcp_pcb* c = connectClient();
  run(60000);
  CHECK(tcpInfo().web == 1);
  CHECK(tcpDropOrphans(80, 10000) == 0);
  tcp_close(srvConn);  // normales Schließen mit lebendem Browser: kein Abbruch nötig
  run(200);
  CHECK(tcpDropOrphans(80, 10000) == 0);
  tcp_abort(c);
  run(130000);

  printf("Eine kleine Antwort (17 Teilstuecke wie im IDF-Webserver):\n");
  std::vector<int> small = {70, 13, 2, 8, 2, 22, 2, 7, 2, 15, 2, 11, 2, 2, 5, 900, 7};
  int sum = 0;
  for (int x : small) sum += x;
  uint32_t m1, m2;
  response(small, false, "bisher (einzeln)", &m1);
  response({sum}, true, "mit Sendepuffer", &m2);
  CHECK(m2 < m1);
  printf("%s\n", fails ? "FEHLGESCHLAGEN" : "OK");
  return fails != 0;
}
