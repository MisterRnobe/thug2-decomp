"""Contract checks without game assets."""
import runpy
import tempfile
from pathlib import Path

api = runpy.run_path(str(Path(__file__).with_name('ru-pack.py')))
compile_rows = api['compile_rows']
en = {'a':r'  Load %m \b7\n%%name','b':'Back','c':'Back'}
good = r'  Загрузить %m \b7\n%%name'
assert compile_rows(en, {'a':good, 'b':''}) == {en['a'].encode():good.encode('cp1251')}
for invalid in [{'missing':'x'}, {'b':'да','c':'нет'}, {'a':good.strip()}, {'a':good[:-1]},
                {'a':good.replace('%m','%t')}, {'a':good.replace(r'\b7',r'\b6')},
                {'a':good.replace(r'\n','\n')}, {'b':'😀'}, {'b':'а'*95}]:
    try:
        compile_rows(en, invalid)
    except ValueError:
        continue
    raise AssertionError(invalid)
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)/'duplicate.json'
    path.write_text('{"a":"1","a":"2"}')
    try:
        api['read'](path)
    except ValueError:
        pass
    else:
        raise AssertionError('duplicate key accepted')
print('OK')
