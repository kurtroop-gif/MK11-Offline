# Changelog / История изменений

## v1.1.5 · 2027-01-02

### EN

- Fixed Towers of Time rewards that appeared on cards but were missing from customization. The plugin now uses short inventory IDs for supported skins, gear, augments and style icons, including rewards already saved in your profile.
- Restart the game after updating. If a preset still points to an old reward ID, select the item again and save the preset.

### RU

- Исправлена выдача наград Башен времени, которые появлялись на карточках, но оставались недоступны в настройках персонажа. Для поддерживаемых обликов, снаряжения, улучшений и значков стиля теперь используются короткие ID. Изменение действует и для наград, уже записанных в профиль.
- После обновления перезапустите игру. Если в сохранённом стиле осталась ссылка на старый ID, выберите предмет заново и сохраните стиль.

SHA-256 `mk11-offline.prx`

`b855aa2bc086ce2e2fe1e75c77120e369495cc9cfdac42ba29047ad32ca39ab6`

## v1.1.4 · 2027-01-02

### EN

- On startup, the plugin grants read access to the active profile for FTP backups. This also applies to existing profiles. Restart the game after updating, then close it completely before downloading `/data/mk11_offline/stable/profiles/<UID>/profile.db`.
- Other processes with access to this path can now read the database. Only the owner has write permission. These permissions persist after rollback. Use FTP only on a trusted network.

### RU

- При открытии профиля плагин разрешает чтение базы для резервного копирования по FTP. Изменение действует и для существующих профилей. После обновления перезапустите игру, затем полностью закройте её и скачайте `/data/mk11_offline/stable/profiles/<UID>/profile.db`.
- Другие процессы с доступом к этому пути смогут читать базу. Право записи остаётся у владельца. Права сохраняются после отката. Включайте FTP только в доверенной сети.

SHA-256 `mk11-offline.prx`

`70da9398c188307e1036b2cd59c34b273608cc587afc27b1bf4db3e1ba666ce0`

## v1.1.3 · 2027-01-02

### EN

- Towers of Time now shows the gold animation and reward cards after an event.
- Level 3 gear keeps its XP. You can remove an augment for 1,000 Koins and equip it again. Reopen the character screen if a slot still shows its previous state.
- Plugin releases now use major.minor.patch. Older OTA clients may display T10103 for 1.1.3. Restart the game after the update.

### RU

- После завершения события в Башнях времени снова появляются золотая анимация и карточки наград.
- Снаряжение третьего уровня сохраняет опыт. Улучшение можно снять за 1 000 монет и установить снова. Если ячейка не обновилась, заново откройте меню персонажа.
- Версии плагина теперь записываются в формате 1.1.3. Старый клиент OTA может показать T10103 при установке этой версии. После обновления перезапустите игру.

SHA-256 `mk11-offline.prx`

`eea75c67886db851d7a0f16c76bb2adddd81b0a8df91f0948b93c9492e234f61`

## T67 · 2026-12-31

### EN

- Gear XP and tower completions now persist. Use a level-up token to unlock augment slots on supported starter gear, change a slot type and equip augments.
- If an equipped slot still reads “Empty”, leave the character screen and reopen it. Removing augments is not supported yet.
- T67 preserves existing equipped augments without granting test items to new profiles. The release PRX matches Stable OTA.

### RU

- Сохраняются опыт снаряжения и прохождения башен. На поддерживаемом начальном снаряжении можно открыть ячейки жетоном, сменить тип ячейки и установить улучшения.
- Если после установки ячейка показывает «ПУСТО», выйдите из меню персонажа и откройте его снова. Снятие улучшений пока недоступно.
- T67 сохраняет установленные улучшения и не выдаёт тестовые предметы новым профилям. Релизный PRX совпадает со Stable OTA.

SHA-256 `mk11-offline.prx`

`07cd6b929fc98d015def8652b0a59ea7268df872d2e3ac41bb4cf7e0686e113e`

## T57 · 2026-12-30

### EN

- Fixed a timer error that could disconnect the game from the local server while moving through the Krypt and return the player to the menu.
- Fixed how the Forge handles failed attempts with an invalid combination of ingredients.

### RU

- Исправлена ошибка таймера, из-за которой при перемещении по Крипте могло прерваться соединение с локальным сервером и игра возвращалась в меню.
- Исправлена обработка неудачной ковки при неверном сочетании ингредиентов.

SHA-256 `mk11-offline.prx`

`53637592c16b7a403915e59a032c6e6d95ee2df018c997945904e01855e941f9`
