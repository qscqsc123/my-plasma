# Translate

## Status

|  Locale  |  Lines  | % Done|
|----------|---------|-------|
| Template |      41 |       |
| cs       |   39/41 |   95% |
| he       |   39/41 |   95% |
| it       |   38/41 |   92% |
| nl       |   39/41 |   95% |
| pl       |   39/41 |   95% |


## New Translations

* Fill out [`template.pot`](template.pot) with your translations then open a [new issue](https://github.com/EliverLara/TahoeLauncher/issues/new), name the file `spanish.txt`, attach the txt file to the issue (drag and drop).

Or if you know how to make a pull request

* Copy the `template.pot` file and name it your locale's code (Eg: `en`/`de`/`fr`) with the extension `.po`. Then fill out all the `msgstr ""`.
* Your region's locale code can be found at: https://stackoverflow.com/questions/3191664/list-of-all-locales-and-their-short-codes/28357857#28357857

## How it works

Since KDE Frameworks v5.37, translations can be bundled with the zipped `*.plasmoid` file downloaded from the store.

* `xgettext` extracts the messages from the source code into a `template.pot`.
* Translators copy the `template.pot` to `fr.po` to translate the French language.
* When the source code is updated, we use `msgmerge` to update the `fr.po` based on the updated `template.pot`.
* When testing or releasing the widget, we convert the `.po` files to their binary `.mo` form with `msgfmt`.

Run the following commands from the directory containing `metadata.json` to rebuild a catalog. Keep the resulting `.mo` file with the corresponding `.po` so the installer bundles the updated translation.

```sh
mkdir -p contents/locale/fr/LC_MESSAGES
msgfmt --check -o contents/locale/fr/LC_MESSAGES/plasma_applet_TahoeLauncher.mo translate/fr.po
```

## Links

* https://develop.kde.org/docs/plasma/widget/translations-i18n/
* https://l10n.kde.org/stats/gui/trunk-kf5/team/fr/plasma-desktop/
* https://techbase.kde.org/Development/Tutorials/Localization/i18n_Build_Systems
* https://api.kde.org/frameworks/ki18n/html/prg_guide.html

> Version 8 of [Zren's i18n scripts](https://github.com/Zren/plasma-applet-lib).
