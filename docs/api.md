# Интеграция с WMS backend

Клиент работает с FastAPI-сервером из репозитория `smartWH-backend`.
Базовый адрес — корень сервера, например `http://127.0.0.1:8000`.
Суффикс `/api` не используется.

Исходный контракт: `smartWH-backend/server/API.md`.
Ошибки backend возвращает как `{"detail": "текст", "code": "код"}`.
`ApiClient` показывает `detail`; код ошибки можно использовать для логики.

## Состояние и карта

### GET /state

Опрашивается каждые 2 секунды.

```json
{
  "cells": [
    {
      "address": "A-1-1",
      "zone": "A",
      "aisle": 1,
      "row": 1,
      "col": 1,
      "capacity": 100,
      "kind": "PICK_FACE",
      "total": 86,
      "fill_percent": 86,
      "rows": [
        {
          "sku": "SKU-0001",
          "name": "Вода питьевая",
          "barcode": "2000000000015",
          "unit": "шт.",
          "category": "Напитки",
          "qty": 86,
          "lot": "LOT-0001"
        }
      ]
    }
  ]
}
```

Клиент группирует ячейки по `zone`. В датасете 40 ячеек: две зоны по 20 мест,
`row = 1`. `fill_percent` приходит с сервера и используется для тепловой карты:

- 0 — свободно;
- 1–50 — низкая загрузка;
- 51–85 — средняя;
- 86–100 — высокая.

`kind` отображается в карточке ячейки (`PICK_FACE`, `STORAGE`).

### GET /cells/{address}/stock

Одна ячейка в том же формате. В текущем интерфейсе не используется, потому что
`/state` уже содержит всё необходимое.

## Товары

### GET /products?q=&in_stock=&limit=&offset=

Клиент запрашивает каталог с `limit=500` и фильтрует локально.

```json
{
  "count": 100,
  "products": [
    {
      "sku": "SKU-0001",
      "name": "Вода питьевая",
      "barcode": "2000000000015",
      "unit": "шт.",
      "category": "Напитки",
      "total": 147
    }
  ]
}
```

Backend также умеет `q` (название, SKU, штрихкод) и `in_stock=true`.
Локальная фильтрация выбрана для мгновенного поиска и точного счётчика
товаров на главной; при росте каталога нужно перейти на `q` + пагинацию.

## Задания

### GET /tasks

Клиент запрашивает все задания и фильтрует локально по вкладкам
«Все / Новые / Выполненные / Отменённые». Это сохраняет точную метрику новых
заданий на главной.

```json
{
  "tasks": [
    {
      "id": 4,
      "type": "pick",
      "type_label": "Отбор",
      "from_address": "A-1-1",
      "to_address": null,
      "qty": 1,
      "status": "new",
      "created_at": "2026-12-05T08:26:58+00:00",
      "done_at": null,
      "cancelled_at": null,
      "scanned_code": null,
      "scanned_address": null,
      "sku": "SKU-0001",
      "product_name": "Вода питьевая",
      "barcode": "2000000000015",
      "unit": "шт."
    }
  ]
}
```

Статусы: `new`, `done`, `cancelled`.

Опрос очереди — каждые 2,5 секунды.

### POST /tasks

```json
{"type": "place", "to_address": "A-1-1", "sku": "SKU-0001", "qty": 10}
{"type": "move", "from_address": "A-1-1", "to_address": "A-1-2", "sku": "SKU-0001", "qty": 4}
{"type": "pick", "from_address": "A-1-2", "sku": "SKU-0001", "qty": 3}
```

Ответ `201` — созданное задание.

Проверка остатка:

- для `pick` диалог получает карту остатков выбранной ячейки, показывает только
  товары из неё и ограничивает `qty` доступным количеством;
- для `move` контроллер проверяет источник перед отправкой;
- дополнительно контроллер проверяет оба адреса по `/state`.

### POST /tasks/{id}/cancel

Отменяет незавершённое задание. Идемпотентно.

```json
{"ok": true, "status": "cancelled", "task": 4, "already": false}
```

Если задание уже выполнено — 409 `already_done`.
Отмена не меняет остатки и не пишется в `/log`.

### POST /tasks/{id}/confirm

```json
{
  "scanned_code": "2000000000015",
  "scanned_address": "A-1-2",
  "actual_qty": 3
}
```

| Поле | Обязательно | Смысл |
| --- | --- | --- |
| `scanned_code` | для `pick` | штрихкод товара |
| `scanned_address` | нет | QR адреса ячейки |
| `actual_qty` | нет | фактическое количество |

Успех:

```json
{
  "ok": true,
  "task": 5,
  "type": "pick",
  "moved": 3,
  "product": "Вода питьевая",
  "cells": [...]
}
```

Особый случай:

```json
{"ok": false, "code": "already_done", "message": "Задание уже выполнено", "task": 5}
```

Клиент ориентируется на `code`, а не только на HTTP-статус.
При 409 (`wrong_product`, `wrong_address`, `insufficient_stock`,
`task_cancelled`) показывает `detail` в диалоге ошибки.

## Журнал

### GET /log?limit=100

Опрашивается каждые 5 секунд.

```json
{
  "entries": [
    {
      "id": 4,
      "task_id": 5,
      "type": "pick",
      "from_address": "A-1-1",
      "to_address": null,
      "product_name": "Вода питьевая",
      "qty": 2,
      "ts": "2026-12-05T07:16:02+00:00"
    }
  ]
}
```

В журнал попадают только успешные подтверждённые операции. Локального файла
журнала нет: сервер — источник истины.

## Соответствие клиентских структур

| Клиент | Поля backend |
| --- | --- |
| `WarehouseMap` / `WarehouseZone` | `cells`, `zone`, `row`, `col` |
| `WarehouseCell` | `address`, `capacity`, `kind`, `total`, `fill_percent`, `rows` |
| `CellStock` | `sku`, `name`, `barcode`, `unit`, `category`, `qty`, `lot` |
| `Product` | `sku`, `name`, `barcode`, `unit`, `category`, `total` |
| `Task` | `id`, `type`, `type_label`, `status`, `qty`, адреса, товар, даты |
| `TaskStatus` | `new`, `done`, `cancelled` |
| `LogEntry` | `id`, `task_id`, `type`, адреса, товар, `qty`, `ts` |

## Тайминги

| Данные | Интервал |
| --- | --- |
| `/state` | 2 000 мс |
| `/tasks` | 2 500 мс |
| `/log` | 5 000 мс |

Запросы одного типа не запускаются параллельно. При недоступном сервере
статус меняется на «Нет связи», повторный запрос уходит по таймеру.
