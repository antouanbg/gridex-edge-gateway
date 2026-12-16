# ROCK Pi E · MQTT · 2026-12-16

## BG

На 09.10.2026 в 19:09 UTC (22:09 българско време) Mac започва изключване.
Последни записи в GrideX по UTC — системни показатели 19:09:12, температура
19:09:22, съобщение за ESP 19:09:31. Mac стартира в 19:12. При стартиране на
посредника има 27 грешки за липсваща libada.3.dylib от старото изпълнимо
копие на Node 26.0.0. В 19:19:11 базата регистрира отпаднала връзка.
Последната промяна на журнала за грешки е в 19:20:03, а настройката на
посредника е променена в 19:20:04 към постоянния път на Node.
Това доказва отказ при стартиране. Точният първи успешен прием след него е неизвестен.

На 16.12.2026 в 17:23 UTC същият процес на ROCK Pi работи от 24.09.
Локалният журнал нараства при три проби за 12 секунди. Има три нишки, работещ
локален сървър и обмен с нод, но няма MQTT сесия. Проверка от контролера с
неговия сертификат потвърди TLS 1.3. Системният журнал пазеше събития само
от 16.12. Точният код на грешката от октомври не може да се докаже.

Тестът по-долу възпроизвежда отпадането на MQTT нишката. GrideX създава
клиента веднъж. При прекратяване на мрежовата нишка липсва проверка, която
да я възстанови. При липса на връзка се пропуска и събирането на системните
показатели за изпращане. Локалният журнал на нода не гарантира история на
температурата и натоварването за пропуснатия период.

Само диагностика. Няма промяна на програма, конфигурация, права, команди,
устройства или работещи услуги. Връщане назад не е нужно. След одобрение да
се провери възстановяване на MQTT в същия процес, без да се нарушават
локалната комуникация и защитите. Приемане след нови записи в двете бази.

## EN

On 2026-10-09 at 19:09 UTC the Mac shut down. Last system samples, temperature
and ESP contact were at 19:09:12, 19:09:22 and 19:09:31 UTC. The Mac booted at
19:12. The relay had 27 loader failures referencing libada.3.dylib via a pinned
Node 26.0.0 path. An offline incident opened at 19:19:11. The error log last
changed at 19:20:03 and the launch configuration at 19:20:04, now using the
stable Node path. The exact first successful relay acceptance is unknown.

On 2026-12-16 at 17:23 UTC the physical service had run since September 24.
Three samples over 12 seconds showed three threads, a growing node journal,
a local listener, an established non-MQTT connection and no MQTT session.
A separate TLS 1.3 check from the board with its own certificate succeeded.
The oldest retained service entry was from Dec 16. The exact October error
code is unavailable. The surviving thread count and lab results strongly
support loss of the MQTT worker. The publisher is created once. Its network
loop has no application supervisor. The main loop skips system samples while
disconnected, so a growing node journal does not prove a system-metric archive.

### Isolated reproduction / Изолирана проба

* Edge checkout b963e27, MQTT source a98ce0e. Live executable SHA-256 prefix
  830be3369896ee37. No binary equivalence claim. Debian ARM64 libmosquitto1
  2.0.21-1 on both board and test. The lab used OpenSSL 3.5.10 and disposable
  identities with no connection to the deployed network.
* Build the existing MqttHealthPublisher.cpp with C++20 and GRIDEX_WITH_MOSQUITTO.
  Run one publisher through a loopback TCP relay to a mutual-TLS broker.
  After a successful publish, close the relay stream at 2 seconds, restore
  the listener at 5 seconds and observe until 16.5 seconds. Repeat with TCP reset.
* Disconnect results 7 (close) and 8 (reset). Both tests dropped from two
  threads to one. No subsequent connection attempt was observed. In a separate
  control run a second client connected at 5 seconds and delivered four
  messages through the restored relay while the first remained offline.
* See upstream [network loop](https://github.com/eclipse-mosquitto/mosquitto/blob/v2.0.21/lib/loop.c#L229-L300)
  and [thread entry](https://github.com/eclipse-mosquitto/mosquitto/blob/v2.0.21/lib/thread_mosq.c#L116-L127).
  Some errors terminate the automatic retry loop.
* Diagnostic only. No live changes, no rollback needed. After approval, require
  automatic recovery with unchanged process ID, uninterrupted node polling,
  unchanged control locks, single active connection, fresh device timestamps in
  GrideX and OpenRemote and one recovery alert. Test repeated outages and
  broker unavailability at startup. No credentials or production addresses in tests.
