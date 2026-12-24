"""Aquila SD copy. Linux + OctoPrint 1.11.8. Never selects or prints a file."""
import json, os, secrets, stat, sys, tempfile, threading, time
from pathlib import Path, PurePosixPath
from importlib.metadata import version
import flask
import octoprint.plugin
from octoprint.access.permissions import Permissions
from octoprint.settings import settings
from .aquila_sd_copy import run_copy, NAME, SAFE_CAP

class Refused(Exception): pass

def wait_for(pred, seconds):
    until=time.monotonic()+seconds
    while time.monotonic()<until:
        if pred(): return True
        time.sleep(.10)
    return bool(pred())

def source_sig(path):
    st=path.stat()
    if not stat.S_ISREG(st.st_mode) or not 0<st.st_size < (1<<32): raise Refused("Not a nonempty regular slice under 4 GiB.")
    return [st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns]

class AquilaPlugin(octoprint.plugin.SimpleApiPlugin,octoprint.plugin.AssetPlugin,octoprint.plugin.StartupPlugin,octoprint.plugin.ShutdownPlugin):
    def __init__(self):
        self.lock=threading.RLock(); self.busy=False; self.restore_thread=None
        self.probe=None; self.stop=False; self.history={}
        self.state={"phase":"idle","done":0,"total":0,"detail":"","path":None,"name":None,"copied":False,"reconnect":"not needed"}
    def initialize(self):
        self.db=Path(self.get_plugin_data_folder())/"copy-state.json"
        if not self.db.exists(): return
        try:
            obj=json.loads(self.db.read_text()); self.history=obj.get("history",{}) if isinstance(obj.get("history",{}),dict) else {}
            last=obj.get("state",{})
            if isinstance(last,dict) and "phase" in last:
                self.state.update({k:last[k] for k in self.state if k in last})
                if self.state["phase"] not in ("idle","done","failed"):
                    self.state.update(phase="failed",reconnect="not verified after server stopped",detail="OctoPrint stopped before the operation completed; the original port and recovery state cannot now be verified. Check connection and SD before using this file.")
        except (OSError,ValueError,TypeError):
            self.state.update(phase="failed",detail="Couldn't read the last transfer record; check the previous connection and card.")
    def _write(self):
        self.db.parent.mkdir(exist_ok=True,parents=True)
        with tempfile.NamedTemporaryFile(mode="w",encoding="utf-8",dir=self.db.parent,delete=False) as f:
            tmp=f.name
            try:
                json.dump({"state":self.state,"history":self.history},f,allow_nan=False)
                f.flush(); os.fsync(f.fileno())
            except Exception:
                os.unlink(tmp); raise
        os.replace(tmp,self.db)
    def _set(self, persist=False, **kw):
        with self.lock:
            self.state.update(kw)
            if persist: self._write()
    def get_assets(self): return {"js":["js/aquila.js"],"css":["css/aquila.css"]}
    def is_api_protected(self): return True
    def get_api_commands(self): return {"copy":["path","confirmedIdle"]}
    def _perm(self,copy=False):
        req=[Permissions.STATUS,Permissions.FILES_LIST]
        if copy: req.extend([Permissions.CONNECTION,Permissions.FILES_UPLOAD,Permissions.FILES_DOWNLOAD,Permissions.CONTROL])
        return all(p.can() for p in req)
    def _path(self, rel):
        if not isinstance(rel,str) or not rel or len(rel)>1024 or any(ch in rel for ch in ("\\","\x00","\n","\r")): raise Refused("Invalid local file path.")
        ps=PurePosixPath(rel)
        if ps.is_absolute() or ps.as_posix()!=rel or any(x.startswith(".") for x in ps.parts) or ps.suffix.lower() not in (".gco",".gcode"): raise Refused("Select a local .gcode or .gco slice, not a path, folder or SD file.")
        root=Path(settings().getBaseFolder("uploads")).resolve(strict=True)
        path=Path(self._file_manager.path_on_disk("local",rel))
        actual=path.resolve(strict=True)
        if not actual.is_relative_to(root) or actual!=root.joinpath(*ps.parts): raise Refused("File resolves outside its exact local upload path or through a symlink.")
        return actual
    def on_api_get(self,request):
        if not self._perm(): return flask.abort(403)
        with self.lock: result=dict(self.state);result["active"]=self.busy; history=dict(self.history)
        shown={}
        for p,record in history.items():
            try:
                if NAME.fullmatch(record["name"]) and source_sig(self._path(p))==record["signature"]: shown[p]=record["name"]
            except (KeyError,ValueError,TypeError,OSError,Refused): pass
        result["mappings"]=shown
        return flask.jsonify(result)
    def _precheck(self):
        p=self._printer; c=getattr(p,"_comm",None)
        if version("OctoPrint")!="1.11.8": raise Refused("Only OctoPrint 1.11.8 is supported.")
        if p.get_state_id()!="OPERATIONAL" or not p.is_ready() or not c or c.isSdFileSelected() or c.isStreaming() or c.isBusy():
            raise Refused("Printer must be connected and idle: no starting, selected SD job, print, pause, recovery or streaming.")
        if os.path.lexists(self._file_manager._recovery_file): raise Refused("OctoPrint has a recovery record; it was left untouched.")
        t=p.get_current_temperatures()
        if not all(isinstance(t.get(k,{}).get("target"),(float,int)) and t[k]["target"]==0 for k in ("tool0","bed")):
            raise Refused("Wait for verified idle nozzle and bed targets (both zero); connection changes may reset the board.")
        for script in ("beforePrinterDisconnected","afterPrinterConnected"):
            data=settings().loadScript("gcode",script,source=True) or ""
            if any(l.split(";",1)[0].strip() for l in data.splitlines()):
                raise Refused("Custom %s G-code is configured; refusing an automatic connection cycle."%script)
        text,port,baud,profile=p.get_current_connection()
        if text!="Operational" or not isinstance(port,str) or not os.path.isabs(port) or baud!=115200 or not isinstance(profile,dict) or not profile.get("id"):
            raise Refused("Need an actual Linux serial port at 115200 and a known OctoPrint printer profile.")
        st=os.stat(port)
        if not stat.S_ISCHR(st.st_mode): raise Refused("Configured serial port is not a character device.")
        return (port,baud,profile["id"],(os.path.realpath(port),st.st_dev,st.st_ino,st.st_rdev),c)
    def on_api_command(self,command,data):
        if not self._perm(True): return flask.abort(403)
        if command!="copy" or data.get("confirmedIdle") is not True or any(k not in ("command","path","confirmedIdle") for k in data):
            return flask.jsonify(error="Copy confirms no active/paused/recoverable job or other serial owner. Supply a local path only."),400
        with self.lock:
            if self.busy or self.stop:return flask.jsonify(error="A transfer is active or OctoPrint is stopping."),409
            try:
                rel=data["path"]; path=self._path(rel); sig=source_sig(path); original=self._precheck()
            except (OSError,ValueError,Refused) as e:return flask.jsonify(error=str(e)),409
            self.busy=True
            name="J"+"".join(secrets.choice("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") for _ in range(7))+".GCO"
            try:
                self._set(True,phase="checking",done=0,total=sig[2],path=rel,name=None,copied=False,reconnect="not needed",detail="Checking firmware and SD state before disconnect.")
                threading.Thread(target=self._work,args=(rel,path,sig,name,original),daemon=True,name="Aquila-fast-SD").start()
            except Exception:
                self.busy=False; raise
        return flask.jsonify(accepted=True),202
    def incoming(self,comm,line,*args,**kwargs):
        with self.lock:
            probe=self.probe
            if probe is not None and probe[0] is comm:
                s=line.strip();s=s[5:].strip() if s.startswith("echo:") else s
                if s.startswith("FIRMWARE_NAME:Marlin 2.1.3h-7Aquila-BLT ") and " MACHINE_TYPE:Aquila " in s: probe[1].add("fw")
                if s in ("Cap:BINARY_FILE_TRANSFER:1",SAFE_CAP,"Not SD printing"):probe[1].add(s)
                if "SD printing byte" in s: probe[1].add("busy")
        return line
    def handle_connect(self,printer,*args,**kwargs):
        # Prevent OctoPrint auto-connect or another API client taking serial mid-transfer.
        with self.lock:return self.busy and self.restore_thread!=threading.get_ident()
    def _offline(self):
        if self._printer.get_current_connection()[0] not in ("Closed","Offline") or self._printer.get_state_id() not in ("OFFLINE","CLOSED"):
            raise Refused("OctoPrint did not release the serial connection; sender did not acquire it.")
    def _restore(self,orig):
        port,baud,profile,identity,_=orig; p=self._printer
        self._set(phase="reconnecting",reconnect="pending",detail="Restoring the original port, baud rate and printer profile.")
        def same():
            state,actual,b,pr=p.get_current_connection()
            return p.get_state_id()=="OPERATIONAL" and state=="Operational" and (actual,b,(pr or {}).get("id"))==(port,baud,profile)
        if same():return "restored"
        self._offline()
        st=os.stat(port)
        if (os.path.realpath(port),st.st_dev,st.st_ino,st.st_rdev)!=identity:
            raise Refused("Original serial device changed; did not connect to a different device.")
        if self.stop:raise Refused("OctoPrint is shutting down; reconnect after restart.")
        with self.lock:self.restore_thread=threading.get_ident()
        try:p.connect(port=port,baudrate=baud,profile=profile)
        finally:
            with self.lock:self.restore_thread=None
        if not wait_for(lambda: same() or p.get_state_id() in ("CLOSED_WITH_ERROR","ERROR"),40) or not same():
            reason=(p.get_error() or p.get_state_string() or "no handshake response").strip()[:250]
            raise Refused("The original port did not reach Operational; OctoPrint reported: "+reason)
        return "restored"
    def _work(self,rel,path,sig,name,orig):
        detached=False;verified=False;error="";rc="not needed"
        try:
            with self.lock:self.probe=(orig[4],set())
            self._printer.commands(["M400","M115","M27"],tags={"plugin:aquilafastsd"})
            expected={"fw","Cap:BINARY_FILE_TRANSFER:1",SAFE_CAP,"Not SD printing"}
            def answered():
                with self.lock:return self.probe is not None and (expected<=self.probe[1] or "busy" in self.probe[1])
            if not wait_for(answered,12):raise Refused("No fresh matching firmware capabilities and idle SD response; kept OctoPrint connected.")
            with self.lock:
                if "busy" in self.probe[1]:raise Refused("Printer reported an SD job; kept OctoPrint connected.")
                self.probe=None
            c=orig[4]
            if not c._jobLock.acquire(timeout=2):raise Refused("Another printer operation owns the job lock.")
            try:
                if self._precheck()!=orig or source_sig(path)!=sig or self.stop:raise Refused("Printer, source or connection changed before disconnect.")
                self._set(True,phase="disconnecting",reconnect="pending",detail="Releasing the idle printer connection.")
                detached=True
                self._printer.disconnect()
            finally:c._jobLock.release()
            def offline():
                try:self._offline();return True
                except Refused:return False
            if not wait_for(offline,15):raise Refused("OctoPrint did not confirm a clean disconnect in 15s.")
            self._set(phase="copying",detail="Transferring. Final verification uses the SD directory and byte count.")
            def check():
                if version("OctoPrint")!="1.11.8":raise Refused("OctoPrint version changed.")
                self._offline()
                st=os.stat(orig[0])
                if (os.path.realpath(orig[0]),st.st_dev,st.st_ino,st.st_rdev)!=orig[3]:raise Refused("Serial device changed during handoff.")
            def progress(done,total):
                if total!=sig[2] or not 0<=done<=total:raise Refused("Unexpected sender progress.")
                self._set(done=done,total=total)
            size,digest=run_copy(path,orig[0],name,check_server=check,progress=progress)
            if size!=sig[2] or source_sig(path)!=sig:raise Refused("Source changed during transfer; not linking this SD copy.")
            verified=True
            with self.lock:
                self.history.pop(rel,None);self.history[rel]={"signature":sig,"name":name,"sha256":digest}
                while len(self.history)>1024: self.history.pop(next(iter(self.history)))
                self._set(True,copied=True,name=name,done=size)
        except Exception as e:
            error=str(e) or type(e).__name__
        finally:
            with self.lock:self.probe=None
            if detached:
                try:rc=self._restore(orig)
                except Exception as e:rc="failed: "+(str(e) or type(e).__name__)
            good=verified and rc=="restored" and not error
            msg=("Copy verified as "+name+".") if verified else ("Copy not verified: "+(error or "interrupted")+".")
            if verified and error:msg+=" Could not save all local metadata: "+error+"."
            if rc=="restored":msg+=" Original OctoPrint connection restored."
            elif rc=="not needed":msg+=" OctoPrint was not disconnected."
            else:msg+=" Reconnect "+rc+". Check the original connection before using the printer."
            with self.lock:
                self.busy=False
                try:self._set(True,phase="done" if good else "failed",detail=msg,copied=verified,reconnect=rc)
                except OSError:self.state["detail"]+=" Last status could not be saved to disk."
    def on_shutdown(self): self.stop=True

__plugin_name__="Aquila Fast SD Copy"
__plugin_pythoncompat__=">=3.9,<3.14"
__plugin_version__="0.3.0"
def __plugin_check__():
    return sys.platform.startswith("linux") and version("OctoPrint")=="1.11.8"

def __plugin_load__():
    global __plugin_implementation__,__plugin_hooks__
    __plugin_implementation__=AquilaPlugin()
    __plugin_hooks__={"octoprint.comm.protocol.gcode.received":__plugin_implementation__.incoming,"octoprint.printer.handle_connect":__plugin_implementation__.handle_connect}
