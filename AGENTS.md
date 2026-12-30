# Security review for third-party pull requests

Review the entire diff, including build scripts and generated files. Block the merge if any check fails or the behavior cannot be verified.

- [ ] Reject prebuilt binaries (`.prx`, `.elf`, `.bin`, `.so`, `.a`, `.dll`, `.exe`), including renamed or embedded copies.
- [ ] Trace all network changes (`sceNet`, `libcurl`, `socket` and wrappers). Verify the purpose, destination and payload of each request, including new URLs, IP addresses and redirects.
- [ ] The OTA client may contact only the official update server. Require signature verification with the public key in [public.h](native/ota/public.h) before installation. Reject alternate endpoints, key substitutions and bypasses. Missing or invalid signatures must stop installation.
- [ ] Reject writes to PS4 system paths (`/system`, `/system_ex`, `/dev`) and reads of sensitive data, including `/user/home` and account dumps. Check resolved paths as well as literals.
- [ ] Reject string obfuscation, hidden `syscall` invocations and changes to files unrelated to the mod’s operation.

# Проверка безопасности сторонних Pull Request

Проверьте весь diff, включая скрипты сборки и сгенерированные файлы. Блокируйте слияние при нарушении любого пункта или если поведение невозможно проверить.

- [ ] Отклоняйте готовые бинарные файлы (`.prx`, `.elf`, `.bin`, `.so`, `.a`, `.dll`, `.exe`), включая переименованные и встроенные копии.
- [ ] Проследите все изменения сетевой активности (`sceNet`, `libcurl`, `socket` и обёртки). Проверьте цель, адрес назначения и данные каждого запроса, включая новые URL, IP и перенаправления.
- [ ] OTA-клиенту разрешён только официальный сервер обновлений. До установки обязательна проверка подписи открытым ключом из [public.h](native/ota/public.h). Отклоняйте альтернативные адреса, подмену ключа и обходы проверки. При отсутствии или неверной подписи установка должна прекращаться.
- [ ] Запрещены запись в системные пути PS4 (`/system`, `/system_ex`, `/dev`) и чтение чувствительных данных, включая `/user/home` и дампы аккаунтов. Проверяйте также фактические пути после разрешения ссылок.
- [ ] Запрещены обфускация строк, скрытые вызовы `syscall` и изменения файлов, не связанные с работой мода.
