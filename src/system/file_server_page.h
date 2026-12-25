#ifndef FILE_SERVER_PAGE_H
#define FILE_SERVER_PAGE_H

#include <pgmspace.h>

// HailCat web file server page. Colour tokens are filled from the live theme at start-up.
static const char FILE_SERVER_PAGE[] PROGMEM = R"fs(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>HailCat File Server</title>
<style>
:root{
  --magenta:{{MAGENTA}};
  --hotpink:{{HOTPINK}};
  --bright:{{BRIGHT}};
  --violet:{{VIOLET}};
  --cyan:{{CYAN}};
  --green:{{GREEN}};
  --dark:{{DARK}};
  --gunmetal:{{GUNMETAL}};
  --panel:{{PANEL}};
  --black:{{BLACK}};
}
*{box-sizing:border-box}
html,body{margin:0;height:100%}
body{background:var(--black);color:var(--cyan);font-family:system-ui,sans-serif;font-size:14px}
#app{display:flex;flex-direction:column;height:100vh;min-height:0}
.mono{font-family:ui-monospace,monospace}
.pane{display:flex;flex-direction:column;min-height:0;min-width:0;background:var(--black);border:1px solid var(--violet)}
.phead{display:flex;align-items:center;justify-content:center;position:relative;padding:10px;background:var(--dark);border-bottom:1px solid var(--violet);font-size:16px;font-weight:600;color:var(--bright)}
.phead .mini{position:absolute;right:8px;font-size:11px;padding:3px 8px}
.pane h2{margin:0;padding:10px;font-size:16px;font-weight:600;text-align:center;color:var(--bright);background:var(--dark);border-bottom:1px solid var(--violet)}
.top{display:flex;flex:1 1 auto;min-height:0;gap:2px}
.explorer{flex:1.35}
.preview{flex:1}
.tree-wrap{flex:1;overflow:auto;padding:8px 6px;font-family:ui-monospace,monospace;font-size:13px}
.tree,.tree ul{list-style:none;margin:0;padding:0}
.tree ul{padding-left:18px}
.tree li{position:relative;padding-left:16px}
.tree li::before{content:"";position:absolute;left:0;top:0;bottom:0;border-left:1px solid var(--violet)}
.tree li::after{content:"";position:absolute;left:0;top:50%;width:13px;border-top:1px solid var(--violet)}
.tree li:last-child::before{top:0;bottom:50%}
.row{display:flex;align-items:center;gap:6px;padding:3px 6px;cursor:pointer;white-space:nowrap;color:var(--cyan);border:1px solid transparent}
.row:hover{background:var(--panel)}
.row.sel{outline:1px dashed var(--magenta);background:var(--panel);color:var(--bright)}
.row.folder-sel{color:var(--bright);background:var(--panel);box-shadow:inset 0 0 0 1px var(--violet)}
.root-row{position:sticky;top:0;z-index:1;background:var(--black);padding-left:6px}
.ico{display:inline-flex;width:14px;height:14px;color:var(--violet);flex:0 0 auto}
.row .name{overflow:hidden;text-overflow:ellipsis}
#preview{flex:1;overflow:auto;margin:0;padding:10px;font-family:ui-monospace,monospace;font-size:13px;white-space:pre-wrap;word-break:break-word;color:var(--cyan)}
.bottom{display:flex;flex:0 0 27%;min-height:195px;gap:2px;margin-top:2px}
.details{flex:1.35;flex-direction:row;justify-content:space-between;gap:10px;padding:10px}
.meta{flex:1;min-width:0}
.meta div{display:flex;gap:8px;margin-bottom:8px;align-items:baseline}
.meta span{color:var(--gunmetal);flex:0 0 92px}
.meta b{font-family:ui-monospace,monospace;font-weight:400;color:var(--cyan);word-break:break-all}
.actions{flex:0 0 128px;display:flex;flex-direction:column;gap:6px}
button{font:inherit;cursor:pointer;border:1px solid var(--violet);background:var(--dark);color:var(--magenta);padding:6px 10px;border-radius:4px}
button:hover:not(:disabled){border-color:var(--magenta);color:var(--bright)}
button:disabled{opacity:.4;cursor:default}
.danger{background:var(--hotpink);border-color:var(--hotpink);color:var(--bright)}
.danger:hover:not(:disabled){border-color:var(--bright);color:var(--bright)}
.download{flex:.55;align-items:center;justify-content:center;gap:8px;padding:10px}
.upload{flex:.85;padding:10px}
.dz{flex:1;border:1px dashed var(--violet);display:flex;flex-direction:column;align-items:center;justify-content:center;gap:10px;padding:10px;text-align:center}
.dz.over{border-color:var(--magenta);background:var(--panel)}
.big{font-family:ui-monospace,monospace;font-size:24px;font-weight:700;padding:10px 26px;background:var(--panel);color:var(--magenta)}
.hint{color:var(--gunmetal);font-size:12px}
.target{color:var(--green);font-size:11px;word-break:break-all}
footer{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:10px 16px;background:var(--dark);border-top:1px solid var(--violet);color:var(--bright);flex:0 0 auto}
.brand{font-size:26px;font-weight:700}
.tag{color:var(--cyan)}
.repo{color:var(--magenta);font-size:12px;text-decoration:none}
@media (max-width:700px){
  #app{height:auto;min-height:100vh}
  .top{flex-direction:column}
  .explorer,.preview{flex:none}
  .tree-wrap{max-height:38vh}
  #preview{max-height:28vh}
  .bottom{flex-direction:column;flex:none;min-height:0}
  .details{flex-direction:column}
  .meta span{flex:0 0 84px}
  .actions{flex:0 0 auto;flex-direction:row;flex-wrap:wrap}
  .actions button{flex:1 1 72px}
  .download,.upload{min-height:140px}
  .brand{font-size:18px}
  footer{flex-direction:column;gap:4px;text-align:center}
}
</style>
</head>
<body>
<div id="app">
  <div class="top">
    <section class="pane explorer">
      <div class="phead">File Explorer <button id="btnNewFolder" class="mini">New Folder</button></div>
      <div class="tree-wrap">
        <div class="row root-row" id="rootRow">
          <span class="ico"><svg viewBox="0 0 16 16" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.2"><path d="M1.5 3.5h4l1.5 1.5h7.5v1.5h-12z"/><path d="M1.5 6.5h13l-1 7h-11z"/></svg></span>
          <span class="name">SD Card /</span>
        </div>
        <ul class="tree" id="tree"></ul>
      </div>
    </section>
    <section class="pane preview">
      <h2>Preview</h2>
      <pre id="preview"></pre>
    </section>
  </div>
  <div class="bottom">
    <section class="pane details">
      <div class="meta">
        <div><span>Filename:</span><b id="mdName">-</b></div>
        <div><span>Type:</span><b id="mdType">-</b></div>
        <div><span>Created At:</span><b id="mdCreated">-</b></div>
        <div><span>Last Edited:</span><b id="mdEdited">-</b></div>
      </div>
      <div class="actions">
        <button id="btnRename">Rename</button>
        <button id="btnCopy">Copy</button>
        <button id="btnCut">Cut</button>
        <button id="btnPaste">Paste</button>
        <button id="btnDelete" class="danger">Delete</button>
      </div>
    </section>
    <section class="pane download">
      <button id="btnDownload" class="big">Download</button>
      <div class="hint">Download selected file</div>
    </section>
    <section class="pane upload">
      <div id="dropzone" class="dz">
        <button id="btnUpload" class="big">Upload</button>
        <div class="hint">Drag a file to upload in the selected folder here or click the button to open file selection</div>
        <div class="target mono" id="targetDir">Target: /</div>
        <input id="fileInput" type="file" hidden>
      </div>
    </section>
  </div>
  <footer>
    <div class="brand mono">HailCat {{FW_VERSION}}</div>
    <div class="tag">Web File Server</div>
    <a class="repo mono" href="https://github.com/stellciaxvx/hailcat">github.com/stellciaxvx/hailcat</a>
  </footer>
</div>
<script>
(function(){
  var $ = function(id){ return document.getElementById(id); };
  var state = {
    root:{name:'',path:'/',isDir:true,items:[],loaded:false,expanded:true},
    selected:null,
    selectedFolder:'/',
    clipboard:null
  };
  var TYPES = {
    bin:'Binary file', png:'PNG image', jpg:'JPEG image', jpeg:'JPEG image',
    gif:'GIF image', bmp:'BMP image', svg:'SVG image',
    txt:'Text file', csv:'Comma-Separated Values file', hc22000:'Hashcat capture',
    pcap:'Packet capture', log:'Log file', json:'JSON file', md:'Markdown document',
    html:'HTML document', htm:'HTML document', css:'Stylesheet', js:'JavaScript file',
    xml:'XML document', yml:'YAML document', yaml:'YAML document',
    pdf:'PDF document', zip:'ZIP archive', gz:'Gzip archive', tar:'TAR archive',
    ino:'Arduino sketch', c:'C source file', cpp:'C++ source file', h:'C header file',
    sh:'Shell script', wav:'WAV audio', mp3:'MP3 audio'
  };
  function joinPath(dir,name){
    if(!dir || dir === '/') return '/' + name;
    if(dir.charAt(dir.length - 1) === '/') dir = dir.slice(0,-1);
    return dir + '/' + name;
  }
  function parentDir(p){
    var i = p.lastIndexOf('/');
    return i <= 0 ? '/' : p.slice(0,i);
  }
  function baseName(p){
    var i = p.lastIndexOf('/');
    return i < 0 ? p : p.slice(i + 1);
  }
  function pad(n){ return n < 10 ? '0' + n : '' + n; }
  function fmtTime(sec){
    if(!sec) return '-';
    var d = new Date(sec * 1000);
    if(isNaN(d.getTime())) return '-';
    return d.getFullYear() + '-' + pad(d.getMonth() + 1) + '-' + pad(d.getDate()) +
           ' ' + pad(d.getHours()) + ':' + pad(d.getMinutes());
  }
  function fileType(name){
    var i = name.lastIndexOf('.');
    if(i < 0) return 'File';
    var ext = name.slice(i + 1).toLowerCase();
    return TYPES[ext] || (ext.toUpperCase() + ' file');
  }
  function icon(isDir, open){
    if(isDir){
      if(open) return '<svg viewBox="0 0 16 16" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.2"><path d="M1.5 3.5h4l1.5 1.5h7.5v1.5h-12z"/><path d="M1.5 6.5h13l-1 7h-11z"/></svg>';
      return '<svg viewBox="0 0 16 16" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.2"><path d="M1.5 3.5h4l1.5 1.5h7.5v8h-13z"/></svg>';
    }
    return '<svg viewBox="0 0 16 16" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.2"><path d="M3.5 1.5h6l3 3v10h-9z"/><path d="M9.5 1.5v3h3"/></svg>';
  }
  function fail(e){ if(e && e.message) alert(e.message); else alert('Request failed'); }
  async function jsonFetch(url, opts){
    var r = await fetch(url, opts);
    var j;
    try { j = await r.json(); } catch(e){ throw new Error('Server error'); }
    if(!j.ok) throw new Error(j.error || 'Request failed');
    return j;
  }
  async function post(url){ return jsonFetch(url, {method:'POST'}); }
  async function syncClock(){
    try {
      await fetch('/api/time?epoch=' + Math.floor(Date.now() / 1000), {method:'POST'});
    } catch(e){}
  }
  async function loadDir(node){
    var j = await jsonFetch('/api/list?dir=' + encodeURIComponent(node.path));
    node.items = (j.items || []).map(function(it){
      return {
        name:it.name, isDir:it.isDir, size:it.size, mtime:it.mtime,
        path:joinPath(node.path, it.name), loaded:false, expanded:false, items:[]
      };
    });
    node.loaded = true;
  }
  function findNode(node, path){
    if(node.path === path) return node;
    var items = node.items || [];
    for(var i = 0; i < items.length; i++){
      if(items[i].isDir){
        var r = findNode(items[i], path);
        if(r) return r;
      }
    }
    return null;
  }
  function setInfo(name, type, edited){
    $('mdName').textContent = name;
    $('mdType').textContent = type;
    $('mdCreated').textContent = '-';
    $('mdEdited').textContent = edited;
  }
  function updateTarget(){ $('targetDir').textContent = 'Target: ' + state.selectedFolder; }
  function updateButtons(){
    var hasSel = !!state.selected;
    var canDownload = hasSel && !state.selected.isDir;
    $('btnRename').disabled = !hasSel;
    $('btnCopy').disabled = !hasSel;
    $('btnCut').disabled = !hasSel;
    $('btnDelete').disabled = !hasSel;
    $('btnDownload').disabled = !canDownload;
    $('btnPaste').disabled = !state.clipboard;
  }
  function renderNodes(nodes, ul){
    nodes.forEach(function(node){
      var li = document.createElement('li');
      var row = document.createElement('div');
      row.className = 'row';
      if(state.selected && state.selected.path === node.path) row.classList.add('sel');
      if(node.isDir && state.selectedFolder === node.path) row.classList.add('folder-sel');
      var ico = document.createElement('span');
      ico.className = 'ico';
      ico.innerHTML = icon(node.isDir, node.expanded);
      var nm = document.createElement('span');
      nm.className = 'name';
      nm.textContent = node.name + (node.isDir ? '/' : '');
      row.appendChild(ico);
      row.appendChild(nm);
      row.addEventListener('click', function(){ onRowClick(node); });
      li.appendChild(row);
      if(node.isDir && node.expanded){
        var sub = document.createElement('ul');
        if(node.loaded){
          renderNodes(node.items, sub);
        } else {
          var sli = document.createElement('li');
          var srow = document.createElement('div');
          srow.className = 'row';
          srow.textContent = 'loading...';
          sli.appendChild(srow);
          sub.appendChild(sli);
        }
        li.appendChild(sub);
      }
      ul.appendChild(li);
    });
  }
  function renderTree(){
    var rr = $('rootRow');
    if(rr) rr.classList.toggle('folder-sel', state.selectedFolder === '/');
    var ul = $('tree');
    ul.innerHTML = '';
    renderNodes(state.root.items || [], ul);
  }
  function selectRoot(){
    state.selectedFolder = '/';
    state.selected = null;
    setInfo('SD Card /', 'Folder', '-');
    $('preview').textContent = 'Selected folder: /';
    updateTarget();
    updateButtons();
    renderTree();
  }
  function clearSelection(){
    state.selected = null;
    $('preview').textContent = '';
    setInfo('-', '-', '-');
    updateButtons();
    renderTree();
  }
  async function onRowClick(node){
    try {
      if(node.isDir){
        state.selectedFolder = node.path;
        state.selected = node;
        setInfo(node.name + '/', 'Folder', fmtTime(node.mtime));
        $('preview').textContent = 'Selected folder: ' + node.path;
        updateTarget();
        updateButtons();
        if(node.loaded){
          node.expanded = !node.expanded;
          renderTree();
        } else {
          node.expanded = true;
          renderTree();
          await loadDir(node);
          renderTree();
        }
      } else {
        state.selected = node;
        state.selectedFolder = parentDir(node.path);
        updateTarget();
        renderTree();
        updateButtons();
        setInfo(node.name, fileType(node.name), fmtTime(node.mtime));
        var r = await fetch('/api/preview?path=' + encodeURIComponent(node.path));
        $('preview').innerHTML = await r.text();
      }
    } catch(e){ fail(e); }
  }
  async function refreshFolder(path){
    try {
      var node = findNode(state.root, path);
      if(!node){
        await loadDir(state.root);
        renderTree();
        return;
      }
      await loadDir(node);
      node.expanded = true;
      renderTree();
    } catch(e){ fail(e); }
  }
  async function upload(file){
    var fd = new FormData();
    fd.append('file', file, file.name);
    try {
      await syncClock();
      await jsonFetch('/api/upload?dir=' + encodeURIComponent(state.selectedFolder), {method:'POST', body:fd});
      $('fileInput').value = '';
      await refreshFolder(state.selectedFolder);
    } catch(e){ fail(e); }
  }
  $('btnNewFolder').addEventListener('click', async function(){
    var name = prompt('New folder name:');
    if(!name) return;
    try {
      await post('/api/mkdir?dir=' + encodeURIComponent(state.selectedFolder) + '&name=' + encodeURIComponent(name));
      await refreshFolder(state.selectedFolder);
    } catch(e){ fail(e); }
  });
  $('btnRename').addEventListener('click', async function(){
    if(!state.selected) return;
    var old = state.selected.name;
    var name = prompt('New name:', old);
    if(!name || name === old) return;
    var parent = parentDir(state.selected.path);
    try {
      await post('/api/rename?path=' + encodeURIComponent(state.selected.path) + '&name=' + encodeURIComponent(name));
      state.selectedFolder = parent;
      updateTarget();
      clearSelection();
      await refreshFolder(parent);
    } catch(e){ fail(e); }
  });
  $('btnCopy').addEventListener('click', function(){
    if(!state.selected) return;
    state.clipboard = {path:state.selected.path, cut:false};
    updateButtons();
  });
  $('btnCut').addEventListener('click', function(){
    if(!state.selected) return;
    state.clipboard = {path:state.selected.path, cut:true};
    updateButtons();
  });
  $('btnPaste').addEventListener('click', async function(){
    if(!state.clipboard) return;
    var src = state.clipboard.path;
    var dst = joinPath(state.selectedFolder, baseName(src));
    var wasCut = state.clipboard.cut;
    var dest = state.selectedFolder;
    var url = (wasCut ? '/api/move' : '/api/copy') + '?src=' + encodeURIComponent(src) + '&dst=' + encodeURIComponent(dst);
    try {
      await post(url);
      if(wasCut){
        state.clipboard = null;
        if(state.selected && (state.selected.path === src || state.selected.path.indexOf(src + '/') === 0)){
          state.selected = null;
          setInfo('-', '-', '-');
          $('preview').textContent = '';
        }
        updateButtons();
        var srcParent = parentDir(src);
        if(srcParent !== dest) await refreshFolder(srcParent);
        await refreshFolder(dest);
      } else {
        updateButtons();
        await refreshFolder(dest);
      }
    } catch(e){ fail(e); }
  });
  $('btnDelete').addEventListener('click', async function(){
    if(!state.selected) return;
    if(!confirm('Delete ' + state.selected.name + '?')) return;
    var parent = parentDir(state.selected.path);
    try {
      await post('/api/delete?path=' + encodeURIComponent(state.selected.path));
      state.selectedFolder = parent;
      updateTarget();
      clearSelection();
      await refreshFolder(parent);
    } catch(e){ fail(e); }
  });
  $('btnDownload').addEventListener('click', function(){
    if(state.selected && !state.selected.isDir) window.location = '/api/download?path=' + encodeURIComponent(state.selected.path);
  });
  $('rootRow').addEventListener('click', selectRoot);
  $('btnUpload').addEventListener('click', function(){ $('fileInput').click(); });
  $('fileInput').addEventListener('change', function(ev){
    if(ev.target.files && ev.target.files[0]) upload(ev.target.files[0]);
  });
  var dz = $('dropzone');
  ['dragenter','dragover'].forEach(function(name){
    dz.addEventListener(name, function(e){ e.preventDefault(); dz.classList.add('over'); });
  });
  ['dragleave','drop'].forEach(function(name){
    dz.addEventListener(name, function(e){ e.preventDefault(); dz.classList.remove('over'); });
  });
  dz.addEventListener('drop', function(e){
    var f = e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files[0];
    if(f) upload(f);
  });
  (async function(){
    updateTarget();
    updateButtons();
    try {
      await loadDir(state.root);
      renderTree();
      syncClock();
    } catch(e){ fail(e); }
  })();
})();
</script>
</body>
</html>)fs";

#endif // FILE_SERVER_PAGE_H
