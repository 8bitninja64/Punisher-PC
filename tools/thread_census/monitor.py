"""External, bounded observation aligned to existing benchmark log markers."""
import json,threading,time,traceback
from census import Census,summarize

class Monitor:
    def __init__(self,process,output):
        self.process=process;self.output=output;self.result=None
        self.worker=threading.Thread(target=self.run,daemon=True);self.worker.start()
    def run(self):
        census=None;start=time.monotonic();marker_ns=None
        try:
            while not (self.output/'measure.trigger').exists():
                if self.process.poll() is not None:raise RuntimeError('Target exited before measurement trigger')
                if time.monotonic()-start>170:raise RuntimeError('Measurement trigger deadline')
                time.sleep(.05)
            # Modules are inventoried after loading, not at process launch.
            census=Census(self.process.pid)
            with (self.output/'run.log').open(errors='replace') as log:
                tail=''
                while True:
                    tail=(tail+log.read())[-8192:]
                    if '[BENCH] measurement started' in tail:
                        marker_ns=time.perf_counter_ns();break
                    if self.process.poll() is not None:raise RuntimeError('Target exited before start marker')
                    if time.monotonic()-start>175:raise RuntimeError('Start marker deadline')
                    time.sleep(.01)
            census.sample();deadline=time.monotonic()+15
            while self.process.poll() is None:
                if time.monotonic()>=deadline:raise RuntimeError('15-second census limit reached')
                time.sleep(.1);census.sample()
            census.sample(False)
            raw=census.report();raw.update(marker_observed_ns=marker_ns,interval_ms=100,complete=True,alignment='First snapshot after external observation of BENCH start marker; last after controlled process exit. Not identical to internal frame boundaries.')
            self.result=summarize(raw);self.result.update(complete=True,alignment=raw['alignment'],marker_to_first_sample_ms=(raw['samples'][0]['begin_ns']-marker_ns)/1e6)
            (self.output/'thread_census.json').write_text(json.dumps(raw,indent=2))
            (self.output/'thread_census_summary.json').write_text(json.dumps(self.result,indent=2))
        except Exception as error:
            self.result=dict(complete=False,error=str(error),traceback=traceback.format_exc())
            if census:self.result['partial']=census.report()
            (self.output/'thread_census_failure.json').write_text(json.dumps(self.result,indent=2))
        finally:
            if census:census.shutdown()
    def finish(self):
        self.worker.join(timeout=17)
        if self.worker.is_alive():raise RuntimeError('Census observer did not stop')
        if not self.result or not self.result['complete']:raise RuntimeError('Census observation incomplete; retained failure report')
        return self.result
