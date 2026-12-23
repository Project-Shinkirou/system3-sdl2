"""Source-only dispatch inventory. No game execution."""
from pathlib import Path
import re,subprocess,csv
sha='2a2c6f836709345894d16ae1cca1caa0460de9e0'
root=Path('.shinki')
def original(path):
    return subprocess.check_output(['git','show',f'{sha}:{path.as_posix()}']).decode().splitlines()
with (root/'branches.txt').open('w',newline='',encoding='utf8') as f:
    out=csv.writer(f,delimiter='\t',lineterminator='\n')
    out.writerow(['file','upstream_line','function','branch_or_dispatch','source','game_validation'])
    for p in sorted(Path('src/sys').glob('nact*.cpp')):
        fn=''
        for i,line in enumerate(original(p),1):
            if re.match(r'^[^\s/].*::\w+\(',line):
                fn=line.strip().split('(')[0]
            found=re.search(r'^(case\b|default:|(?:else )?if\s*\(|switch\s*\(|while\s*\(|for\s*\()',line.strip())
            if found:
                out.writerow([p.name,i,fn,line.strip().split('//')[0].strip(),'upstream','untested'])
