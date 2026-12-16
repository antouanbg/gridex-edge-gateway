# Telemetry journal recovery contract v1 / Договор v1 за възстановяване на telemetry journal

**[Следваща версия / Next release · #28](https://github.com/antouanbg/gridex-edge-gateway/issues/28)**
· 16.12.2026 · Store & Forward

Планирано за следващата версия на всички Edge контролери. Срокът за локална
история е 30 дни. Техническата схема остава проект за преглед преди реализация.
Днешният клиент възстановява само текущата връзка.

Scheduled for the next release across all Edge controllers. Local history
covers 30 days. The technical design remains a draft for review before
implementation. The deployed client restores only live delivery.

## English

### Scope and safety

The existing ROCK Pi journal remains local, bounded and observation-only. The
future recovery path is **at-least-once delivery with backend deduplication**:
an interrupted delivery may repeat a record, but the backend accepts it once.
It must use only the Site Router VPN and private, mutually authenticated MQTT.
It must not expose the ROCK Pi filesystem, add a public listener, route OT/BESS
to the backend, unlock writes or carry an inverter/BESS command.

### Roles

| Component | Future responsibility | Explicitly excluded |
|---|---|---|
| ROCK Pi journal | Append bounded normalized observations locally. | Export, acknowledgement and replay in the current release. |
| Edge exporter | Read eligible records, publish outbound and retain its delivery checkpoint. | Device commands, driver changes and inbound control. |
| Private MQTT broker | Transport authenticated record and acknowledgement messages. | Public listener and command channel. |
| Backend recovery worker | Authenticate, validate, deduplicate and persist records before acknowledgement. | Direct OT access and device control. |
| OpenRemote | Backfill approved historical metrics and preserve the latest reading. | Raw journal storage and acknowledgement authority. |

### Required v1 records

The current journal has only a process-local `sequence`; it is **not** export
compatible. A future Edge migration must append a durable UUID `recordId` at
creation. It must never use a node address, credential, VPN value or a control
payload as record data.

```json
{
  "schemaVersion": 1,
  "recordId": "uuid",
  "siteId": "logical-site-id",
  "gatewayId": "logical-gateway-id",
  "observedAt": "RFC3339 UTC timestamp",
  "kind": "snapshot | transition",
  "slot": 1,
  "pollStatus": "online | transport_failure | identity_failure | telemetry_failure",
  "previousPollStatus": "optional status",
  "telemetry": { "online": true, "consecutiveFailures": 0, "values": "normalized safe values" }
}
```

The private MQTT topic names are logical templates, not deployment values:

```text
gridex/v1/journal/records
gridex/v1/journal/acks
```

Tenant/site authorization comes from the mutually authenticated client identity
and backend policy, not an untrusted topic field. An acknowledgement contains
only `schemaVersion`, `recordId`, `status` and `acceptedAt`. `accepted` and
`duplicate` advance the local delivery checkpoint; `rejected` keeps the record
and creates an operator-visible ingestion error. The acknowledgement channel is
not a control channel and cannot alter a driver, relay, power setpoint or
commissioning gate.

### Persistence and recovery rules

The backend stores every accepted record in GrideX PostgreSQL/Timescale with
`record_id` as the unique deduplication key, plus logical site/gateway IDs,
observation time, ingestion time, kind, normalized payload and audit outcome.
The backend acknowledges only after commit. All controllers must retain a
rolling 30 days of normalized node and system measurements even without MQTT.
Size storage for configured sampling rates. Check capacity under load, after a
restart and at the retention boundary. Report storage loss or expired gaps.
A receipt must not shorten the window. Server retention is unchanged.

On reconnect, identify missing intervals and retry unacknowledged observations
with bounded backoff alongside live data. Preserve UTC observation time and
deduplicate across restarts. Backfill authorized historical measurements in
GrideX and OpenRemote without overwriting newer values. Keep raw records in
GrideX. Notify after verifying both histories. Report any remaining gaps
separately. Never generate measurements for periods without recorded samples.

### Approval and acceptance criteria

Before implementation, approve this contract and the identity/retention policy.
The coordinated Edge and Backend Pull Requests must prove:

1. duplicate, reordered, broker-outage, restart and acknowledgement-loss cases;
2. no duplicate PostgreSQL records for one `recordId`;
3. no export of endpoints, secrets, VPN data or control payloads;
4. no MQTT command subscription or device write; and
5. 30 days of node and system history across downtime and restart, including
   storage exhaustion and delayed acknowledgements at the retention boundary.
6. Verify both histories and their latest readings before issuing a recovery
   notification. Distinguish a partial recovery from a complete one.

## Български

### Обхват и безопасност

Съществуващият журнал на ROCK Pi остава локален, ограничен по размер и само за
наблюдение. Бъдещият recovery път е **at-least-once доставка с backend
deduplication**: прекъсната доставка може да повтори запис, но backend-ът го
приема само веднъж. Ползват се единствено Site Router VPN и private,
взаимно удостоверен MQTT. Не се излага файловата система на ROCK Pi, не се
добавя публичен listener, не се route-ва OT/BESS към backend, не се отключват
write-ове и не се пренасят inverter/BESS команди.

### Роли

| Компонент | Бъдеща отговорност | Изрично изключено |
|---|---|---|
| ROCK Pi journal | Локално добавяне на ограничени нормализирани наблюдения. | Export, acknowledgement и replay в текущия release. |
| Edge exporter | Чете допустими записи, публикува outbound и пази delivery checkpoint. | Device команди, driver промени и inbound control. |
| Private MQTT broker | Пренася удостоверени record и acknowledgement съобщения. | Public listener и command channel. |
| Backend recovery worker | Удостоверява, валидира, deduplicate-ва и пази записи преди acknowledgement. | Директен OT достъп и device control. |
| OpenRemote | Попълва историята на разрешените показатели и запазва най-новата стойност. | Съхранение на суровия журнал и потвърждение към Edge. |

### Задължителни v1 записи

Текущият журнал има само process-local `sequence`; той **не е** съвместим с
export. Бъдеща Edge миграция трябва да добавя устойчив UUID `recordId` при
създаване. Той никога не използва node адрес, credential, VPN стойност или
control payload като данни в записа.

```json
{
  "schemaVersion": 1,
  "recordId": "uuid",
  "siteId": "logical-site-id",
  "gatewayId": "logical-gateway-id",
  "observedAt": "RFC3339 UTC timestamp",
  "kind": "snapshot | transition",
  "slot": 1,
  "pollStatus": "online | transport_failure | identity_failure | telemetry_failure",
  "previousPollStatus": "optional status",
  "telemetry": { "online": true, "consecutiveFailures": 0, "values": "normalized safe values" }
}
```

Private MQTT topic имената са логически шаблони, а не deployment стойности:

```text
gridex/v1/journal/records
gridex/v1/journal/acks
```

Tenant/site authorization идва от взаимно удостоверената client identity и
backend policy, а не от недоверено topic поле. Acknowledgement съдържа само
`schemaVersion`, `recordId`, `status` и `acceptedAt`. `accepted` и `duplicate`
придвижват local delivery checkpoint; `rejected` запазва записа и създава
операторски видима ingestion грешка. Acknowledgement каналът не е control
канал и не може да променя driver, relay, power setpoint или commissioning gate.

### Правила за съхранение и възстановяване

Backend-ът пази всеки приет запис в GrideX PostgreSQL/Timescale с `record_id`
като unique deduplication ключ, плюс логически site/gateway ID, време на
наблюдение, време на приемане, kind, нормализиран payload и audit резултат.
Сървърът потвърждава едва след траен запис. Всеки контролер пази локално
последните 30 дни измервания на възлите и системни показатели, включително
без MQTT. Изчислете мястото според честотата на измерване. Проверете капацитета
при натоварване, рестарт и на границата на срока. Отбелязвайте загуби поради
липса на място или изтекъл срок. Потвърждението не съкращава периода.
Срокът за съхранение на сървъра остава непроменен.

След свързване откривайте пропуските и повтаряйте непотвърдените записи с
ограничено изчакване, успоредно с текущите данни. Запазете оригиналното време
в UTC и предотвратявайте дублиране дори след рестарт. Попълнете разрешените
исторически измервания в GrideX и OpenRemote, без да презаписвате по-нови
стойности. Суровият журнал остава в GrideX. Известете след проверка в двете
системи. Отбележете останалите пропуски отделно, без да създавате фиктивни данни.

### Одобрение и приемателни критерии

Преди имплементация се одобряват този договор и identity/retention policy.
Координираните Edge и Backend Pull Request-и трябва да докажат:

1. duplicate, reordered, broker-outage, restart и acknowledgement-loss случаи;
2. липса на duplicate PostgreSQL записи за един `recordId`;
3. липса на export на endpoints, secrets, VPN данни или control payload-и;
4. липса на MQTT command subscription или device write; и
5. 30 дни история на възлите и системните показатели при прекъсване и рестарт,
   с тестове за запълнен диск и забавени потвърждения на границата на срока.
6. Проверете двете истории и последните им стойности преди известяване.
   Разграничавайте частичното от пълното възстановяване.
