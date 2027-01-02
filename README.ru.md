[English](README.md) | [Русский](README.ru.md)

# MK11 Offline · 1.1.3

Исходный код неофициального офлайн-плагина для Mortal Kombat 11 на PS4, CUSA11379. Целевая версия игры 1.30 с модифицированным комплектом 1.31. Репозиторий предназначен для проверки кода, самостоятельной сборки и совместной разработки. Игра, модифицированный патч, DLC, сохранения и ключи подписи сюда не входят.

**Для игроков** — [как работает плагин, что он сохраняет, как отключить OTA и удалить PRX](TRANSPARENCY.md). Версия 1.1.3 возвращает окно наград Башен времени, сохраняет опыт третьего уровня и позволяет снимать улучшения за 1 000 монет. Если ячейка не обновилась, выйдите из меню персонажа и откройте его снова. [Список изменений](CHANGELOG.md)

При обновлении с прежней версии уведомление может показать T10103. Это код версии 1.1.3. Перезапустите игру после установки.

## Проверить имеющийся файл

Проверка SHA-256 не запускает плагин и не требует подключения к PS4. Сравните контрольную сумму также с источником, которому доверяете. Для проверки подписи пакета дополнительно нужен Python-пакет cryptography.

```sh
python3 build-support/verify.py /path/to/mk11-offline.prx
python3 build-support/verify.py /path/to/mk11-offline.prx --ota /path/to/mk11.ota
```

SHA-256 релизного PRX версии 1.1.3

```text
eea75c67886db851d7a0f16c76bb2adddd81b0a8df91f0948b93c9492e234f61
```

## Карта кода

| Где смотреть | Что проверять |
|---|---|
| [plugin_main.c](native/plugin_main.c) и [worker.c](native/worker.c) | Запуск, перехваты, рабочие потоки и остановка |
| [login.c](native/login.c) и [ws.c](native/ws.c) | Локальные HTTP и WebSocket, маршруты, таймеры |
| [profile.c](native/profile.c), [transactions.c](native/transactions.c) | SQLite, инвентарь, транзакции Крипты и Кузница |
| [client43.h](native/client43.h), [install.h](native/ota/install.h), [public.h](native/ota/public.h) | HTTPS, проверка пакета, открытый ключ и замена файла |
| [server](server) | Эталонная реализация Python и источник таблиц для сборки. Для игры с PRX отдельный Python-сервер не нужен |
| [ota-server](ota-server) | Сервер обновлений на Go. Требует доверенного локального прокси с перезаписью X-OTA-IP. Конфигурация хоста и секреты исключены |

Каталог native содержит итоговые исходники после применения внутренних генераторов 1.1.3. Числа в именах указывают, на каком этапе разработки добавлен компонент. В native/diagnostics оставлены только заголовки, участвующие в релизной сборке. Сетевая диагностика D55 и D56 в релиз не входит.

## Сборка на Linux x86-64

Проверенная среда — Clang и LLD 18, GNU binutils, Bash, patch, Python 3.12. Сценарий [build.sh](build.sh) работает локально. Потребуются отдельно подготовленные входные данные. Одного git clone недостаточно.

1. Задайте OO_PS4_TOOLCHAIN как абсолютный путь к корню [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain), где находятся link.x, include, lib и bin/linux/create-fself. В проверенной среде SHA-256 link.x равен `e52b4bf39ecf6db66c861d130fe89a67aec6e34c5af394faf60331a1655769c1`, а create-fself — `6232098c3eed1b801c97ae90f271315b898c11c5c630831abce7331b502f952c`.
2. Поместите исходники [GoldHEN Plugins SDK](https://github.com/GoldHEN/GoldHEN_Plugins_SDK) ревизии `bcea3c7ef01dac6d7f9f49ebf9e90fe66d86f5f7` в vendor/GoldHEN_Plugins_SDK. [Изменение Detour](build-support/Detour.patch) применяется к копии в каталоге сборки.
3. Распакуйте исходники CPython 3.11.11 в work/standalone/Python-3.11.11 и SQLite 3.47.2 amalgamation в work/standalone/sqlite-amalgamation-3470200.
4. Подготовьте три локальных входа из своей копии игры. Это файлы данных. Журналы вашей консоли, учётные данные, профиль и старая версия плагина для сборки не нужны.

| Путь | Формат |
|---|---|
| logs/ps4_items.txt | TSV, колонки guid, name, character, slot |
| logs/sequences/sequences.txt | TSV, GUID последовательности, GUID первого определения и имя |
| runtime/PortalDefinitions.mko | Определения башен для CUSA11379 1.30 |

Проверочные суммы перечислены в [inputs.sha256](build-support/inputs.sha256). Экспорт двух TSV из игры в этот репозиторий пока не входит. Для точного повторения 1.1.3 нужны совпадающие входы. Файлы игры и пользовательские дампы в issues не отправляйте.

```sh
export OO_PS4_TOOLCHAIN=/absolute/path/to/PS4Toolchain
export PS4_LD=ld.lld-18
export PS4_CC=clang-18
export MK11_TEST_PRX=/path/to/previous/mk11-offline.prx
bash build.sh
```

Сборка выводит путь к PRX и проверяет его SHA-256. Другие версии инструментов могут изменить байты. Скрипт не устанавливает результат на консоль и не подписывает OTA. Перед запуском самостоятельно проверьте все компоненты и сделайте резервные копии.

## Проверки для разработчиков

Перед сборкой укажите в `MK11_TEST_PRX` путь к PRX предыдущего релиза с GitHub. Для сборки и подписи нужны Python с cryptography, компилятор C и Go 1.24+. Перед подписью проверки повторяются на новом PRX. Любая ошибка останавливает операцию.

Для каждого OTA скопируйте списки `### EN` и `### RU` из [CHANGELOG.md](CHANGELOG.md) в notes.md и замените исправления. Выполните `python3 build-support/changelog.py 1.1.4 notes.md /path/to/mk11-offline.prx >release.md` с нужной версией и проверенным PRX. Сверьте дату UTC и хеш, включите журнал в коммит и используйте содержимое release.md без изменений для GitHub Release.

Из корня репозитория можно проверить обработку рецептов и WebSocket на синтетических данных. Проверка OTA использует одноразовый тестовый ключ и временный каталог.

```sh
python3 -m unittest discover -s tests
python3 native/ota/test.py /path/to/mk11-offline.prx
(cd ota-server && GO111MODULE=off go test .)
```

Для сервера OTA нужен Go с os.OpenRoot (1.24+). Плагин проверяет подпись ключом из public.h. Подписанные третьими лицами пакеты с другим ключом оригинальная 1.1.3 не принимает.

[Лицензия MIT](LICENSE) распространяется на собственный код проекта. См. [сторонние компоненты](THIRD_PARTY_NOTICES.md) и [правила сообщений об ошибках](SECURITY.md). Проект не связан с правообладателями игры.
