#pragma once
// Startet den Webserver (eigene Aufgabe, esp_http_server)
void webBegin();
// Lebenszeichen anstoßen (alle 10 s aus der Netz-Aufgabe): die Server-Aufgabe trägt g.hbWeb ein, wenn sie dazu kommt
void webHeartbeat();
// Passwort-Hash (PBKDF2-HMAC-SHA256) für das Webinterface
void webHashPassword(const char* pass, const char* saltHex, char outHex65[65]);
