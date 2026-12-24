/* SPDX-License-Identifier: MIT. Uses the file template in OctoPrint 1.11.8 only. */
$(function () {
    function AquilaFastSDViewModel(params) {
        var self=this, files=params[0], login=params[1], access=params[2], printer=params[3],
            timer=null, inFlight=false, running=false, initialized=false;
        self.status=ko.observable({phase:"idle",active:false,done:0,total:0,mappings:{}});
        var canRead=function(){return login.hasAllPermissions(access.permissions.STATUS,access.permissions.FILES_LIST);};
        var canCopy=function(){return canRead() && login.hasAllPermissions(access.permissions.FILES_UPLOAD,access.permissions.FILES_DOWNLOAD,access.permissions.CONNECTION,access.permissions.CONTROL);};
        function poll(delay) {
            window.clearTimeout(timer); if(!initialized || !canRead()) return;
            timer=window.setTimeout(function(){
                if(inFlight) { poll(350);return; }
                inFlight=true;
                OctoPrint.simpleApiGet("aquilafastsd").done(function(s){self.status(s);running=!!s.active;})
                    .fail(function(x){if(running){self.status({phase:"unknown",active:true,mappings:self.status().mappings||{},detail:"Connection to OctoPrint lost; transfer and reconnect are not yet verified.",done:0,total:0});}})
                    .always(function(){inFlight=false;poll(running?350:8000);});
            },delay);
        }
        files.aquilaCanShow=function(f){return canCopy() && f.origin==="local" && /\.(gcode|gco)$/i.test(f.name);};
        files.aquilaCanClick=function(){return canCopy() && !self.status().active && printer.isReady() && !printer.isPrinting() && !printer.isPaused();};
        files.aquilaLastName=function(f){var m=self.status().mappings||{};return Object.prototype.hasOwnProperty.call(m,f.path)?m[f.path]:"";};
        files.aquilaCopy=function(f,event){
            if(event) {event.preventDefault();event.stopPropagation();}
            if(!files.aquilaCanClick() || !files.aquilaCanShow(f)) return false;
            var old=self.status();self.status({active:true,phase:"checking",detail:"Checking before copy…",path:f.path,total:f.size||0,done:0,mappings:old.mappings||{}});
            running=true;
            OctoPrint.simpleApiCommand("aquilafastsd","copy",{path:f.path,confirmedIdle:true})
                .done(function(){poll(0);}).fail(function(x){
                    var text=(x.responseJSON && (x.responseJSON.error||x.responseJSON.description)) || "Request refused or OctoPrint unavailable.";
                    self.status({active:false,phase:"failed",detail:text,done:0,total:0,mappings:old.mappings||{}});
                    running=false; new PNotify({title:"Fast SD copy not started",text:text,text_escape:true,type:"error",hide:false});poll(8000);
                });
            return false;
        };
        self.onBeforeBinding=function(){
            var t=document.getElementById("files_template_machinecode");
            if(!t || t.textContent.indexOf("aquila-copy-file")!==-1)return;
            var box='<div data-bind="if: $root.aquilaCanShow($data)" class="aquila-row">'+
                '<button type="button" class="btn btn-mini aquila-copy-file" data-bind="enable: $root.aquilaCanClick(), click: $root.aquilaCopy, clickBubble: false" title="Copy only. Click confirms no active, paused or recoverable job or other serial owner."><i class="fas fa-sd-card" aria-hidden="true"></i> Copy to SD (fast)</button>'+
                ' <span class="aquila-copy-name" data-bind="visible: $root.aquilaLastName($data), text: $root.aquilaLastName($data) ? \'Last copied as: \' + $root.aquilaLastName($data) : \'\'"></span></div>';
            t.textContent+=box;
        };
        self.onStartup=self.onBeforeBinding;
        self.onStartupComplete=function(){
            if(!initialized){
                var node=document.createElement("section");node.className="aquila-fast-status";node.id="aquila-fast-status";
                node.innerHTML='<small class="muted aquila-confirm">Fast SD copy disconnects and reconnects the printer. Click only if there is no active, paused or recoverable job and no other serial owner.</small>'+
                  '<div data-bind="visible: status().phase !== \'idle\'" aria-live="polite"><strong>Fast SD copy: </strong><span data-bind="text: status().detail"></span>'+
                  '<div data-bind="visible: status().active && status().total"><progress style="width:100%" aria-label="SD copy progress" data-bind="attr:{max:status().total||1, value:status().done||0}"></progress>'+
                  '<small data-bind="text: (status().done||0).toLocaleString()+\' / \'+(status().total||0).toLocaleString()+\' source bytes\'"></small></div></div>';
                var list=document.querySelector('.gcode_files[data-test-id="files-list"]');
                if(list && list.parentNode) {list.parentNode.insertBefore(node,list);ko.applyBindings(self,node);}
                initialized=true;
            }
            poll(0);
        };
        self.onDataUpdaterReconnect=function(){poll(0);};
        self.onUserLoggedIn=function(){poll(0);};
        self.onUserLoggedOut=function(){window.clearTimeout(timer);self.status({phase:"idle",active:false,done:0,total:0,mappings:{}});};
    }
    OCTOPRINT_VIEWMODELS.push({construct:AquilaFastSDViewModel,dependencies:["filesViewModel","loginStateViewModel","accessViewModel","printerStateViewModel"],elements:[]});
});
