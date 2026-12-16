# ROCK Pi E · MQTT · 2026-12-16

## Внедряване на пилотния контролер / Pilot deployment

**BG** · 16.12.2026, UTC. PR #26 е слята в main като f98f657. При първия
опит около 17:46 проверката за идентичност на процеса веднага след старта
завърши с код 15. Предишният файл бе върнат автоматично. Точната причина
за неуспешната проверка не е установена. При повторението проверката изчака
стартирането и сравни контролната сума на работещата програма с тествания
файл. Активирана в 17:47:35, с една MQTT връзка, същия процес след 45 секунди,
непроменена конфигурация и забранени записи към оборудването. Резервното
копие е на контролера. Устройството и сървърите не са рестартирани.

**EN** · 2026-12-16, UTC. PR #26 merged to main as f98f657. At approximately
17:46 the immediate post-start process identity check returned code 15.
Automatic rollback restored the previous binary. The exact reason for that
check failure was not established. The second check waited for startup and
verified the running executable against the tested binary. Active at 17:47:35,
with one MQTT session, the same PID after 45 seconds, unchanged configuration
and equipment writes disabled. The controller holds a private backup. Neither
the board nor the servers rebooted.

- ARM64 SHA-256 `9c2219e6f20c4071662646aa31395dd7ffda46ea5924eba03d9d26c5f3226e26`.
- GrideX и OpenRemote записаха шестте показателя в 17:47:36 и 17:48:06 UTC.
  Статусът е healthy. Няма потвърден имейл за възстановяване. Историческите
  пропуски остават. Реалната връзка не е прекъсвана нарочно.
- Both stores recorded all six metrics at 17:47:36 and 17:48:06 UTC. The
  heartbeat is healthy. Recovery email delivery is unconfirmed. Historical
  gaps remain. No outage was forced on the live connection.
- При следващо обновяване проверете хеша на работещия файл след стартиране,
  стабилен процес, един MQTT сокет и две нови серии в двете бази.
- For future updates verify the executable hash after startup, stable process,
  one MQTT socket and two fresh batches in both stores.

## Поправка в кода / Source fix · 2026-12-16

**BG** · Собственикът поиска софтуерна поправка без рестарт. Няма промяна
по физическото устройство, екраните, командите, защитите или правата.
Приложението управлява една мрежова нишка. При отказ на връзката, грешка
в TLS или прекъсване на MQTT тя освобождава клиента и прави нов опит след
5, 10, 30 и след това по 60 секунди. След приет вход следващото прекъсване
отново започва от 5 секунди. Времето за самото свързване се добавя към
изчакването. Новата сесия използва същата самоличност и проверка на сертификата.
Локалният журнал работи независимо. Няма възстановяване на пропуснати системни проби.

**EN** · The owner requested a source repair without a restart. No live device,
UI, commands, safety gates or access rights changed. One application worker
owns the connection. Connection, TLS or MQTT failure releases the client and
schedules a fresh attempt after 5, 10, 30 and then 60 seconds repeatedly.
A successful CONNACK resets the delay. Connection time is additional. The
session retains its identity and certificate checks. Local journaling continues
independently. Missing system samples are not reconstructed.

### Проверка / Verification

- Старият код от 7f4916a не планира повторен опит в новия тест.
  При междинната поправка рязко затваряне прекрати процеса със SIGPIPE.
  Защитата е само в MQTT нишката и на сокета при macOS.
- The regression test failed on 7f4916a with no retry. A TCP reset during
  development also exposed SIGPIPE. The fix scopes protection to the MQTT
  worker and, on macOS, the socket. It leaves process-wide handlers unchanged.
- Debian ARM64, libmosquitto 2.0.21-1 · 9/9. macOS ARM64, libmosquitto 2.1.2 ·
  9/9. macOS без MQTT / MQTT disabled · 8/8. Test dependencies are Python 3
  with SSL, OpenSSL CLI and libmosquitto development headers.

```sh
cmake -S base-rockpie -B build-rock -DGRIDEX_REQUIRE_MQTT=ON
cmake --build build-rock -j2
ctest --test-dir build-rock -R gridex_mqtt_recovery_test --no-tests=error -V
ctest --test-dir build-rock --output-on-failure
```

- Тестът проверява липсващ сървър при старт, грешно име в сертификата,
  прекъсване и TCP reset, нови измервания с QoS 1 и спиране по време на изчакване.
  В отделна изолирана проба с цялата услуга локалният журнал на тестовия
  възел нарасна от 8 на 16 записа при спрян брокер. Същият процес изпрати
  състояние, данни за възела и системни показатели след връщане на брокера.
- The test covers startup without a broker, certificate name mismatch,
  repeated close/reset, fresh QoS 1 measurements and shutdown during backoff.
  A separate full-service run used a disposable mutual-TLS Mosquitto broker,
  loopback endpoints and writes disabled. During an eight-second broker outage
  the test node journal grew from 8 to 16 records. The same process delivered
  health, node and system topics after broker recovery. No field hardware was used.

### Първоначален план преди пускането / Original pre-deployment plan

- След преглед и сливане в main проверете версията на кода. Помощните скриптове
  вече изискват main с новия клиент. Старият диагностичен клон е неподходящ.
  Пускането изисква отделен прозорец за смяна на програмата и рестарт само
  на услугата. Запазете предишния изпълним файл и конфигурацията за връщане.
  Проверете нови времеви отметки в GrideX и OpenRemote и известието за възстановяване.
- Review and merge to main before use. Both helper scripts now require the
  updated client on main. Their source checks rejected the old and accepted
  the fixed code. No live installer ran. Save the previous binary and configuration
  for rollback. During a separately approved maintenance window replace the
  binary and restart only the service. Verify fresh GrideX and OpenRemote
  timestamps and the recovery notification. Restore the saved pair if acceptance
  fails. See the pilot deployment entry above for the outcome.

## Първоначална диагностика / Initial diagnosis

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
