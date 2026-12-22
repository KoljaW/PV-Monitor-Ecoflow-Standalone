#include "tcp_care.h"

#include <lwip/opt.h>
#include <lwip/priv/tcp_priv.h>
#include <lwip/tcp.h>
#include <lwip/tcpip.h>

namespace {
// Alle Zugriffe auf die Verbindungslisten nur mit der Sperre der Netzwerkaufgabe (LWIP_TCPIP_CORE_LOCKING)
struct CoreLock {
  CoreLock() { LOCK_TCPIP_CORE(); }
  ~CoreLock() { UNLOCK_TCPIP_CORE(); }
};

// Vom Programm schon geschlossen; der Rest läuft nur noch in lwIP. (FIN_WAIT_2 und TIME_WAIT haben eigene Zeitlimits
// und halten keine Daten mehr.)
bool isOrphan(const tcp_pcb* p) { return p->state == FIN_WAIT_1 || p->state == CLOSING || p->state == LAST_ACK; }

uint32_t queuedBytes(const tcp_pcb* p) { return p->snd_lbb - p->lastack; }
}  // namespace

TcpInfo tcpInfo() {
  TcpInfo i;
  CoreLock l;
  for (const tcp_pcb* p = tcp_active_pcbs; p; p = p->next) {
    if (isOrphan(p)) i.orphans++;
    else if (p->local_port == 80) i.web++;
    else i.other++;
    i.unacked += queuedBytes(p);
  }
  for (const tcp_pcb* p = tcp_tw_pcbs; p; p = p->next) i.timeWait++;
  return i;
}

int tcpDropOrphans(uint16_t localPort, uint32_t idleMs) {
  CoreLock l;
  int n = 0;
  // tcp_abort() ändert die Liste: nach jedem Abbruch von vorn beginnen
  for (tcp_pcb* p = tcp_active_pcbs; p;) {
    // tmr = Zeitpunkt des letzten empfangenen Pakets, in Schritten von TCP_SLOW_INTERVAL
    if (p->local_port == localPort && isOrphan(p) && (tcp_ticks - p->tmr) * TCP_SLOW_INTERVAL > idleMs) {
      tcp_abort(p);
      ++n;
      p = tcp_active_pcbs;
    } else {
      p = p->next;
    }
  }
  return n;
}
