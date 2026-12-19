#pragma once
void webBegin();
void webHandle();
// Passwort-Hash (PBKDF2-HMAC-SHA256) für das Webinterface
void webHashPassword(const char* pass, const char* saltHex, char outHex65[65]);
