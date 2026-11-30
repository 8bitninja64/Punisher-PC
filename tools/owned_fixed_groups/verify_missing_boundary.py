"""Require the deliberate missing-drain defect to fail for the intended reason."""
import os,subprocess,sys
env=os.environ.copy();env['PUNISHER_OWNED_SKIP_BOUNDARY']='1'
r=subprocess.run([sys.argv[1],'--owned-boundaries'],env=env,capture_output=True,text=True,timeout=45)
print(r.stdout);print(r.stderr)
if r.returncode!=1 or 'pending group crossed boundary scenario=0' not in r.stderr:
    raise SystemExit('Missing-boundary control did not fail as required')
