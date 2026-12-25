# publish.py android|desktop FILE BUILD VERSION : gives a finished build to everybody.
#  - the branch "updates" gets the file and update.json, LuxGram looks there for new versions;
#  - the page "Releases" gets the same file, for people who download it themselves.
# A build that people have already is never put out for the second time.
# From the environment: GH_TOKEN, GITHUB_REPOSITORY, NEWS (what is new), for the PC also KEY_FILE and KEY_PASSWORD.
import base64, hashlib, json, os, pathlib, shutil, subprocess, sys
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import news as texts

kind, file, build, version = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
repo = os.environ['GITHUB_REPOSITORY']
news = os.environ.get('NEWS', '').strip()
here = pathlib.Path(__file__).parent
work = pathlib.Path(os.environ.get('RUNNER_TEMP', '.')) / 'publish'
LIMIT = 99 * 1024 * 1024  # GitHub takes no files over 100 MB into a branch.

def run(*command, **more):
    return subprocess.run(command, check=True, stdout=subprocess.PIPE, **more).stdout

def git(*command, **more):
    return run('git', *command, **more).decode().strip()

def published():
    if not git('ls-remote', 'origin', 'refs/heads/updates'):
        return None
    git('fetch', '--quiet', '--depth=1', 'origin', 'refs/heads/updates')
    return json.loads(git('show', 'FETCH_HEAD:update.json'))

def sign(text):
    key = work / 'key.pem'
    try:
        run('openssl', 'pkcs12', '-in', os.environ['KEY_FILE'], '-nocerts', '-nodes', '-passin', 'env:KEY_PASSWORD', '-out', str(key))
        (work / 'text').write_bytes(text)
        run('openssl', 'dgst', '-sha256', '-sign', str(key), '-out', str(work / 'sign'), str(work / 'text'))
        # The programs that people have accept only this key.
        run('openssl', 'dgst', '-sha256', '-verify', str(here / 'luxgram-public.pem'), '-signature', str(work / 'sign'), str(work / 'text'))
        return base64.b64encode((work / 'sign').read_bytes()).decode()
    finally:
        key.unlink(missing_ok=True)

def page(name, size):
    lines = {
        'android': ('LuxGram для Android', 'Нужен Android 6 или новее, 64-битный.',
            '*In English: this is the latest LuxGram for Android, the link above downloads the APK. The app updates itself from here, the sources are in the branch main.*'),
        'desktop': ('LuxGram для Windows', 'Распакуй в любую папку и открой LuxGram.exe. Нужна 64-битная Windows 10 или 11.',
            '*In English: this is the latest LuxGram for Windows. Unpack the archive anywhere and open LuxGram.exe. The program updates itself from here, the sources are in the branch main.*'),
    }[kind]
    text = '# %s, сборка %d\n\n**[Скачать %s](https://github.com/%s/releases/download/build-%d/%s)** (%.0f МБ). %s\n\n' % (
        lines[0], build, name, repo, build, name, size / 1048576, lines[1])
    if news:
        text += '## Что нового\n\n' + ''.join(
            ''.join('\\' + c if c in '<>*_`[]#|\\' else c for c in line) + '  \n' for line in news.splitlines()) + '\n'
    text += 'Дальше LuxGram обновляется сам. Здесь всегда только последняя версия, исходники в ветке [main](https://github.com/%s).\n\n%s\n' % (repo, lines[2])
    return text

def update(data, name):
    out = work / 'updates'
    out.mkdir()
    sha256 = hashlib.sha256(data).hexdigest()
    info = {'build': build, 'version': version}
    if kind == 'android':
        if len(data) > LIMIT:
            sys.exit('the APK is too big for the branch')
        (out / name).write_bytes(data)
        info |= {'file': name, 'size': len(data), 'sha256': sha256, 'min_sdk': 23}
    else:
        parts = [name] if len(data) <= LIMIT else ['%s.%03d' % (name, i + 1) for i in range((len(data) + LIMIT - 1) // LIMIT)]
        for i, part in enumerate(parts):
            (out / part).write_bytes(data[i * LIMIT:(i + 1) * LIMIT])
        text = 'luxgram-pc\n%d\n%d\n%s\n' % (build, len(data), sha256)
        info |= {'size': len(data), 'sha256': sha256, 'parts': parts, 'sign': sign(text.encode())}
    info |= texts.fields(kind, build, news, texts.older(now) if now else {})
    with open(out / 'update.json', 'w', encoding='utf-8', newline='\n') as f:
        json.dump(info, f, ensure_ascii=False, indent=1)
    (out / 'README.md').write_text(page(name, len(data)), encoding='utf-8', newline='\n')
    # One commit without a history, so the old files do not pile up.
    environment = dict(os.environ, GIT_INDEX_FILE=str(work / 'index'))
    for f in sorted(out.iterdir()):
        blob = git('hash-object', '-w', '--no-filters', str(f))
        git('update-index', '--add', '--cacheinfo', '100644,%s,%s' % (blob, f.name), env=environment)
    commit = git('-c', 'user.name=github-actions[bot]', '-c', 'user.email=41898282+github-actions[bot]@users.noreply.github.com',
        'commit-tree', git('write-tree', env=environment), '-m', 'LuxGram %s, build %d' % (version, build))
    git('push', '--quiet', '--force', 'origin', commit + ':refs/heads/updates')
    print('updates: build %d, %.1f MB' % (build, len(data) / 1e6))

shutil.rmtree(work, ignore_errors=True)
work.mkdir(parents=True)
name = ('LuxGram-%d.apk' if kind == 'android' else 'LuxGram-PC-%d.zip') % build
now = published()
if now and now['build'] > build:
    sys.exit('people already have a newer build %d' % now['build'])
if now and now['build'] == build:
    # It was put out from the computer of the author: the release gets exactly the same file.
    data = b''.join(run('git', 'show', 'FETCH_HEAD:' + part) for part in now.get('parts') or [now['file']])
    if hashlib.sha256(data).hexdigest() != now['sha256']:
        sys.exit('the file in the branch "updates" is broken')
    news = now.get('latest') or now.get('news') or news
    print('updates: build %d is there already' % build)
else:
    data = pathlib.Path(file).read_bytes()
    update(data, name)
# The page comes last: if something above goes wrong, the next run sees that there is no page yet and does everything again.
asset = work / name
asset.write_bytes(data)
# Nobody sees this line. The computer of the author looks for it: from then on it sends only the sources and leaves the rest to GitHub.
mark = '\n\n<!-- built by GitHub -->' if os.environ.get('MODE') == 'release' else ''
if subprocess.run(['gh', 'release', 'view', 'build-%d' % build, '--repo', repo], capture_output=True).returncode:
    run('gh', 'release', 'create', 'build-%d' % build, str(asset), '--repo', repo, '--target', os.environ['GITHUB_SHA'],
        '--title', 'LuxGram %s, сборка %d' % (version, build), '--notes', (news or 'LuxGram %s' % version) + mark, '--latest')
    print('release: build-%d' % build)
