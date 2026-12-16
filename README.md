# Rumsnod

Sensornod för hotellrum på ESP32: dörrkontakt, rörelsesensor och temperatur. Noden avgör om rummet
är upptaget och skickar händelser till en liten ingest-server som sparar dem i PostgreSQL.
Byggt för att lära mig mikrokontroller i C++ på riktigt, med samma krav som en produkt i drift:
den får inte tappa data när wifi försvinner, och servern får inte räkna dubbelt när noden skickar om.

```
[reed + PIR + NTC] -> ESP32 (C++/Arduino) -> HTTP POST /ingest (TypeScript) -> PostgreSQL
```

## Firmware (`src/`, `lib/rumsnod/`)

All logik som går att testa ligger i hårdvaruoberoende klasser i `lib/rumsnod` och körs i tester på
datorn. `src/main.cpp` är bara kopplingen till pinnar, wifi och HTTP.

| Klass | Vad den löser |
|---|---|
| `Debouncer` | Studsande dörrkontakt. Godtar ett nytt läge först när signalen varit stabil. Klarar att `millis()` slår runt efter 49 dagar. |
| `RingBuffer<T,N>` | Händelser väntar här utan heap. `peek` + `drop` gör att inget tas bort förrän servern kvitterat. Full buffert skriver över det äldsta och räknar förlusten. |
| `OccupancyTracker` | Dörren stängs och rörelse ses efteråt = upptaget. Dörren stängs och ingen rörelse på 10 min = rummet lämnat. |
| `Backoff` | Exponentiell väntetid med tak och jitter, så att hundra rum inte hamrar servern samtidigt efter ett avbrott. |
| `encodeBatch` | JSON utan dynamiskt minne. Skriver inget alls om bufferten är för liten, hellre än ett halvt paket. |

Koppling (finns som `diagram.json` för Wokwi-simulatorn): reed-kontakt GPIO27 mot GND med intern
pull-up, PIR på GPIO26, NTC 10k i spänningsdelare på GPIO34, status-LED på GPIO2.

```bash
pio test -e native                                  # 12 enhetstester på datorn
cp src/config.example.h src/config.h && pio run -e esp32dev   # bygg för ESP32
```

## Ingest-server (`server/`)

Node 22 + TypeScript utan ramverk. Validerar varje batch strikt (node-id, händelsetyp, rimlig
temperatur, max 256 händelser, max 64 kB) och sparar i en transaktion.

- **Avdubbling:** primärnyckel `(node_id, seq)` med `ON CONFLICT DO NOTHING`. Om svaret till noden
  tappas skickar den om samma batch, och då blir det inga dubbletter.
- **Förlustsiffran** från noden läggs bara på när batchen gav nya rader, annars räknas en omsändning
  två gånger (det hittade integrationstestet).
- **503 vid databasfel**, så att noden behåller batchen och försöker igen.
- Vyn `room_status` ger senaste beläggning per rum.

```bash
psql "$DATABASE_URL" -f db/schema.sql
cd server && npm install && npm test   # 6 tester, varav 1 mot riktig PostgreSQL om DATABASE_URL finns
```

Kontraktet mellan delarna är låst i båda ändar: firmware-testet `test_payload_exact_json` och
servertestet läser exakt samma JSON-sträng.

## Inte gjort än

- Kört på fysisk hårdvara. Koden är byggd för ESP32 och simulerbar i Wokwi, men inte lödd ihop.
- TLS och autentisering per nod. Nästa steg är en nyckel per nod i headern och HTTPS.
- OTA-uppdatering av firmware.
