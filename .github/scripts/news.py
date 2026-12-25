# What is new, also for people who have missed some versions.
# update.json gets three fields:
#  - "latest": the text of this build, and "history": the older ones. LuxGram shows what is newer than itself;
#  - "news": everything in one text, for the versions that cannot do that yet (Android up to 55, Windows up to 14).
import json

LAST_OLD = {'android': 55, 'desktop': 14}
LIMIT = 40 * 1024  # The program reads 64 KB of the list.

def title(kind, build):
    return ('Сборка %d' if kind == 'android' else 'Windows %d') % build

def older(previous):
    """{build: text} from the update.json that people have now."""
    result = {int(one['build']): one['news'] for one in previous.get('history', [])}
    text = previous.get('latest') or ('' if 'history' in previous else previous.get('news'))
    if text:
        result[int(previous['build'])] = text
    return result

def fields(kind, build, text, texts):
    """The three fields for a build with this text; texts is {build: text} of the older ones."""
    history = []
    for number in sorted((n for n in texts if n < build and texts[n].strip()), reverse=True):
        history.append({'build': number, 'news': texts[number].strip()})
        if len(json.dumps(history, ensure_ascii=False).encode()) > LIMIT // 2:
            history.pop()
            break
    def join(some):
        return '\n\n'.join('%s:\n%s' % (title(kind, one['build']), one['news']) for one in some)
    missed = [one for one in history if one['build'] > LAST_OLD[kind]]
    known = [one for one in history if one['build'] <= LAST_OLD[kind]]
    everything = text
    if missed:
        everything = join(([{'build': build, 'news': text}] if text else []) + missed)
    if known:
        everything += '\n\nЕсли у тебя версия ещё старее, вот что было раньше.\n\n' + join(known)
    return {'news': everything.strip(), 'latest': text, 'history': history}
