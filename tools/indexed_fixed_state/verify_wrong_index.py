import os,subprocess,sys
run=subprocess.run([sys.argv[1],'--indexed-states'],env={**os.environ,'PUNISHER_INDEXED_STATE_BROKEN':'1'},capture_output=True,text=True,timeout=60)
assert run.returncode==1 and 'indexed-state output mismatch' in run.stdout,(run.returncode,run.stdout,run.stderr)
print('Wrong state index rejected by visible output comparison')
