# Rumsnod

[![CI](https://github.com/christian-gregorcik/rumsnod/actions/workflows/ci.yml/badge.svg)](https://github.com/christian-gregorcik/rumsnod/actions/workflows/ci.yml)

En sensornod för hotellrum byggd på ESP32. Den läser av dörren, en rörelsesensor och temperaturen,
räknar ut om rummet är upptaget och skickar händelserna till en liten server som sparar dem i
PostgreSQL. Receptionen kan sedan se vilka rum som är tomma, till exempel för att städa eller sänka
värmen.

```
reed-kontakt ─┐
PIR ──────────┼─> ESP32 (C++) ──HTTPS──> ingest (Node/TypeScript) ──> PostgreSQL ──> GET /rooms
NTC ──────────┘
```

## Vad som var svårt

Det mesta här handlar om vad som händer när något går fel, inte om själva sensorerna.

**Nätet försvinner.** Händelser ligger i en ringbuffert i RAM (256 platser, ingen heap) och tas
bort först när servern har svarat 200. Går nätet ner länge skrivs de äldsta över, och noden talar
om hur många som tappades så att det syns på serversidan.

**Svaret kommer inte fram.** Då skickar noden samma batch igen. Varje händelse har nyckeln
`(nod, boot, seq)` i databasen, så en omsändning blir inga dubbletter.

**Noden startar om.** `seq` börjar om på 1 efter en omstart. Utan mer information skulle servern
tro att alla nya händelser var omsändningar och kasta dem. Därför räknar noden upp en
boot-räknare i flash vid varje start, och den ingår i nyckeln.

**`millis()` slår runt efter 49 dagar.** Allt som räknar tid använder en 64-bitars upptid
(`Uptime.h`), annars kunde ett rum markeras som tomt i förtid precis vid övergången.

**Noden har ingen klocka.** Varje batch skickar med nodens upptid. Servern räknar ut när varje
händelse hände som `mottagen - (now - t)`, vilket stämmer inom nätverksfördröjningen.

**Rörelsesensorn ljuger i början.** En HC-SR501 ger falsklarm första minuten efter strömpåslag,
så rörelse ignoreras då.

## Säkerhet

- Varje nod har en egen nyckel (`rum-412.<32 slumpbytes>`). Servern sparar bara en SHA-256 av
  hemligheten och jämför i konstant tid. En nod kan bara skriva som sig själv (annars 403).
- Noden pratar bara HTTPS och verifierar serverns certifikat mot en inlagd rot-CA.
- Gränser per nod (10 anrop i följd, sedan 1/s) och för misslyckade inloggningar per adress.
- Max 64 kB per anrop, max 256 händelser per batch, strikt validering av varje fält.
  Allt konstigt ger 400 med en läsbar orsak i stället för att sparas.
- `GET /rooms` kräver en separat admin-token på minst 32 tecken.
- Tidsgränser för långsamma klienter, och ingen cache på svaren.

## Firmware

Logiken ligger i hårdvaruoberoende klasser i `lib/rumsnod/` och testas på datorn.
`src/main.cpp` kopplar ihop dem med pinnar, wifi och HTTP.

| Fil | Gör |
|---|---|
| `Debouncer.h` | Avstudsar dörrkontakten |
| `OccupancyTracker` i `Occupancy.h` | Dörr stängd + rörelse = upptaget, dörr stängd + ingen rörelse på 10 min = tomt |
| `RingBuffer.h` | Kö för händelser som väntar på nätet |
| `Backoff.h` | Exponentiell väntetid med jitter mellan försök |
| `Thermistor.cpp` | ADC-värde till tiondels grader, avbrott och kortslutning ger ogiltigt värde |
| `Payload.cpp` | JSON utan dynamiskt minne; skriver inget hellre än halva paket |
| `Uptime.h` | 64-bitars upptid |

Watchdog på 30 s startar om noden om något hänger sig, och HTTP har 5 s timeout så att ett
hängande anrop inte triggar den.

Koppling: reed-kontakt GPIO27 mot GND (intern pull-up), PIR GPIO26, NTC 10k i spänningsdelare med
10k på GPIO34 (ADC1, som fungerar samtidigt som wifi), lysdiod GPIO2. `diagram.json` öppnas i
Wokwi-simulatorn.

```bash
pio test -e native                     # 21 enhetstester
cp src/config.example.h src/config.h   # fyll i wifi, nod-id, nyckel, URL och CA
pio run -e esp32dev -t upload
```

## Server

```bash
cp .env.example .env                   # sätt DB_PASSWORD och ADMIN_TOKEN
docker compose up -d
docker compose exec ingest node dist/scripts/add-node.js rum-412 "Rum 412"   # skriver ut nyckeln en gång
curl -H "Authorization: Bearer $ADMIN_TOKEN" localhost:3000/rooms
```

Utan Docker: `psql -f db/schema.sql`, sedan `cd server && npm ci && npm test`. Testerna (18 st)
kör mot en riktig PostgreSQL när `DATABASE_URL` är satt. Formatet mellan nod och server är låst i
båda ändar: firmware-testet `test_payload_exact_json` och servertestet använder samma JSON-sträng.

## Inte gjort

- Testad i simulator och med enhetstester, inte på ett lött kort i ett riktigt rum än.
- Ingen OTA-uppdatering av firmware.
- Nyckeln ligger i klartext i flash. Flash-kryptering på ESP32 är nästa steg för noder som sitter
  där gäster kommer åt dem.
