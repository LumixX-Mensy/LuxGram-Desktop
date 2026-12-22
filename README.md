# LuxGram Desktop

![LuxGram](Telegram/Resources/art/icon128.png)

[ English | [Русский](README-RU.md) ]

LuxGram is an unofficial Telegram client. Everything in it is free and can be switched on in the settings. Only Telegram Stars cost money, they belong to Telegram itself.

Other versions: [Android](https://github.com/LumixX-Mensy/LuxGram-Android), [iOS](https://github.com/LumixX-Mensy/LuxGram-iOS).

## Install

1. Download the `.zip` archive from [Releases](https://github.com/LumixX-Mensy/LuxGram-Desktop/releases/latest).
2. Unpack it into any folder where the program will stay.
3. Open `LuxGram.exe` and log in like in the usual Telegram.

There is nothing to install. Windows may warn that it does not know the author: press More info → Run anyway. You need 64-bit Windows 10 or 11.

## Features

**Privacy**

- Ghost mode: others do not see that you read a message, watched a story, are typing or are online. Each part has its own switch, and the ones that are on are shown as icons next to the search field.
- Your phone number can be hidden inside the program, so that nobody sees it over your shoulder.
- Place and time of shooting, the camera model and the author's name are removed from photos, videos and documents before they are sent.
- Streamer mode hides the window from screen recording.

**Messages**

- Deleted messages stay in the chat with a mark, and you choose its color. Edited messages keep their earlier versions.
- Text from protected groups and channels can be copied, and messages can be forwarded.
- The message menu is yours to arrange: tick the items you need and see at once what it will look like.
- Filters hide messages by your own rules.
- Folder tags in the chat list work without a subscription.

**Appearance**

- Ten styles: Classic, Bright day, Night, Dark blue, Arctic, Hacker, Snowfall with falling snow, Sunset, GTA 6 and Liquid glass with see-through menus and panels.
- Shape of avatars, rounding of messages, size of stickers, fonts, an app icon in eight colors.

**Voice changer**

- Five voices for voice and video messages: child, girl, man, rough man and demon. The voice is chosen in the settings or with the mask button while you record.
- An artificial voice says your words, your own one isn't in the message at all, so no program can bring it back. The words, the accent and the manner of speaking stay: somebody who knows you well may guess by them.
- Everything happens on your device, the sound isn't sent anywhere for this.

**Video messages**

- The usual circle or a square with the whole frame, with a choice of size and quality.
- While you record you see the resolution, the frame rate, the bitrate and the approximate size of the file.
- A brightness slider removes glare during the recording if the camera allows it, a zoom slider brings things closer.

Settings can be saved to a file and loaded on another computer. Nothing about your account gets into that file.

## Updates

The newest version is always in the branch [updates](https://github.com/LumixX-Mensy/LuxGram-Desktop/tree/updates).

Twice a day LuxGram looks into that branch for a new version. If there is one, a button appears below the chats: you can read what has changed, download it and restart the program. An update is only installed if the author has signed it. The check can be switched off: Settings → LuxGram settings → Other.

## Make it yours

The code is open: change whatever you want and build your own version. The easiest way needs no programs on your computer, GitHub does everything:

1. Press Fork at the top of the page. You get your own copy.
2. Get an `api_id` and `api_hash` at [my.telegram.org](https://my.telegram.org). In your copy open Settings → Secrets and variables → Actions and add them as `API_ID` and `API_HASH`.
3. Edit the files with the pencil right on the site.
4. Open Actions, switch them on, choose Build and press Run workflow. The first build takes hours, the next ones are faster. `LuxGram-own` with the finished program is at the bottom of the page.

Where things are:

- `Telegram/SourceFiles/ayu/features/lux`: the features of LuxGram, such as the styles, the snow, the sliders and the updates
- `Telegram/SourceFiles/ayu/ui/settings`: the settings pages
- `Telegram/Resources/langs/lang.strings`: the texts, the Russian ones of LuxGram are in `lux_ru.json` next to it
- `Telegram/Resources/art`: the icons of the program

If you share your version, the GPL asks you to open its code too.

## Building on a computer

You need your own `api_id` and `api_hash` from [my.telegram.org](https://my.telegram.org). There are no keys in this repository.

- [Windows](docs/building-win.md)
- [macOS](docs/building-mac.md)
- [Linux](docs/building-linux.md)

Only the Windows x64 version is built and checked by the author. The code for macOS and Linux is here, but nobody has checked it in LuxGram.

### Building on GitHub

GitHub builds LuxGram for Windows from these sources itself, see [build.yml](.github/workflows/build.yml). When `kBuild` in `Telegram/SourceFiles/ayu/features/lux/lux_update.cpp` grows, the finished program appears in Releases and in the branch `updates`.

Without keys the sources are only compiled. With `API_ID` and `API_HASH` you get a build for yourself. To let your copy publish releases, raise `kBuild` and add the secrets `KEY_P12` (your signing key, a PKCS12 file in Base64) and `KEY_PASSWORD` in Settings → Secrets and variables → Actions. Put the public half of your key into `lux_update.cpp` and `.github/scripts/luxgram-public.pem`. The first run also builds Qt and the other libraries, this takes hours.

## Based on

LuxGram is made from the open source code of [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) and [AyuGram Desktop](https://github.com/AyuGram/AyuGramDesktop). Parts of AyuGram came from [Kotatogram](https://github.com/kotatogram/kotatogram-desktop), [64Gram](https://github.com/TDesktop-x64/tdesktop) and [Forkgram](https://github.com/forkgram/tdesktop). The authors of these programs have nothing to do with LuxGram and are not responsible for it.

Libraries: [JSON for Modern C++](https://github.com/nlohmann/json), [SQLite](https://github.com/sqlite/sqlite), [sqlite_orm](https://github.com/fnc12/sqlite_orm). Some of the icons are from the [Solar Icon Set](https://www.figma.com/community/file/1166831539721848736).

## License

The code is available under GNU GPL version 3 with the OpenSSL exception, like Telegram Desktop. See [LICENSE](LICENSE) and [LEGAL](LEGAL).
