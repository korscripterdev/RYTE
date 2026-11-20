#include "web/ShaderPreview.h"

#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "web/ShaderSource.h"
#include "web/WebEngine.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QWebEngineView>

namespace {

// The preview page: WebGL 2, three meshes, an orbit camera, textures and the shader from push().
const char *const kPage = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><style>
html,body{margin:0;height:100%;overflow:hidden;font:12px -apple-system,"Segoe UI",sans-serif;color:#ddd;background:#1b1b1f}
body.checker{background:repeating-conic-gradient(#3a3a40 0 25%,#26262b 0 50%) 0 0/24px 24px}
body.light{background:#f2f2f2;color:#222}
canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
#bar{position:absolute;left:8px;top:8px;right:8px;display:flex;flex-wrap:wrap;gap:4px;align-items:center;z-index:2}
#bar button,#bar select,#bar label{background:rgba(30,30,34,.82);color:#e6e6e6;border:1px solid rgba(255,255,255,.14);border-radius:6px;padding:4px 9px;font:inherit;cursor:pointer}
#bar button.on{background:#3d6df2;border-color:#3d6df2;color:#fff}
#bar input[type=file]{display:none}
#err{position:absolute;left:8px;right:8px;bottom:34px;max-height:45%;overflow:auto;white-space:pre-wrap;font:12px ui-monospace,Menlo,Consolas,monospace;
 background:rgba(120,20,24,.92);color:#fff;border-radius:8px;padding:10px;display:none;z-index:2}
#note{position:absolute;left:10px;right:10px;bottom:8px;opacity:.75;z-index:2}
</style></head><body class="checker">
<canvas id="c"></canvas>
<div id="bar">
 <button data-mesh="sphere" class="on">Sphere</button><button data-mesh="cube">Cube</button><button data-mesh="sprite">Sprite</button>
 <select id="tex"><option value="checker">Checker texture</option><option value="uv">UV texture</option><option value="circle">Alpha circle</option><option value="none">White</option></select>
 <label>Image…<input id="file" type="file" accept="image/*"></label>
 <button id="light">Preview light</button><button id="spin" class="on">Rotate</button>
 <select id="bg"><option value="checker">Checker background</option><option value="dark">Dark</option><option value="light">Light</option></select>
</div>
<div id="err"></div><div id="note"></div>
<script>
const cv=document.getElementById('c'),gl=cv.getContext('webgl2',{alpha:true,premultipliedAlpha:false,antialias:true});
const err=document.getElementById('err'),noteEl=document.getElementById('note');
let prog=null,mesh='sphere',lightOn=false,spin=true,yaw=0.6,pitch=0.35,dist=3.2,t0=performance.now(),mouse=[0,0,0,0],spinT=0;
if(!gl){err.style.display='block';err.textContent='WebGL 2 is not available here.';}
const VS=`#version 300 es
in vec3 aPos;in vec3 aNormal;in vec2 aUv;uniform mat4 uModel;uniform mat4 uViewProj;
out vec2 vUv;out vec3 vNormal;out vec3 vWorldPos;
void main(){vec4 w=uModel*vec4(aPos,1.0);vWorldPos=w.xyz;vNormal=normalize(mat3(uModel)*aNormal);vUv=aUv;gl_Position=uViewProj*w;}`;
function mul(a,b){const o=new Float32Array(16);for(let i=0;i<4;i++)for(let j=0;j<4;j++){let s=0;for(let k=0;k<4;k++)s+=a[k*4+j]*b[i*4+k];o[i*4+j]=s;}return o;}
function persp(f,a,n,fa){const t=1/Math.tan(f/2);return new Float32Array([t/a,0,0,0,0,t,0,0,0,0,(fa+n)/(n-fa),-1,0,0,2*fa*n/(n-fa),0]);}
function lookAt(e){const z=norm(e),x=norm(cross([0,1,0],z)),y=cross(z,x);return new Float32Array([x[0],y[0],z[0],0,x[1],y[1],z[1],0,x[2],y[2],z[2],0,-dot(x,e),-dot(y,e),-dot(z,e),1]);}
function rotY(a){const c=Math.cos(a),s=Math.sin(a);return new Float32Array([c,0,-s,0,0,1,0,0,s,0,c,0,0,0,0,1]);}
function rotX(a){const c=Math.cos(a),s=Math.sin(a);return new Float32Array([1,0,0,0,0,c,s,0,0,-s,c,0,0,0,0,1]);}
function norm(v){const l=Math.hypot(...v)||1;return v.map(x=>x/l);}function cross(a,b){return[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];}function dot(a,b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
function sphere(){const p=[],n=[],u=[],ix=[],R=48,C=64;for(let i=0;i<=R;i++){const th=i*Math.PI/R;for(let j=0;j<=C;j++){const ph=j*2*Math.PI/C,x=Math.sin(th)*Math.cos(ph),y=Math.cos(th),z=Math.sin(th)*Math.sin(ph);p.push(x,y,z);n.push(x,y,z);u.push(j/C,1-i/R);}}
 for(let i=0;i<R;i++)for(let j=0;j<C;j++){const a=i*(C+1)+j,b=a+C+1;ix.push(a,b,a+1,b,b+1,a+1);}return{p,n,u,ix};}
function cube(){const p=[],n=[],u=[],ix=[];const F=[[0,0,1],[0,0,-1],[1,0,0],[-1,0,0],[0,1,0],[0,-1,0]];
 F.forEach((f,k)=>{const up=Math.abs(f[1])>0?[0,0,1]:[0,1,0],r=cross(up,f);for(const [a,b] of [[-1,-1],[1,-1],[1,1],[-1,1]]){p.push(.75*(f[0]+a*r[0]+b*up[0]),.75*(f[1]+a*r[1]+b*up[1]),.75*(f[2]+a*r[2]+b*up[2]));n.push(...f);u.push((a+1)/2,(b+1)/2);}const o=k*4;ix.push(o,o+1,o+2,o,o+2,o+3);});return{p,n,u,ix};}
function sprite(){return{p:[-1,-1,0,1,-1,0,1,1,0,-1,1,0],n:[0,0,1,0,0,1,0,0,1,0,0,1],u:[0,0,1,0,1,1,0,1],ix:[0,1,2,0,2,3]};}
const meshes={};
function upload(m){const vao=gl.createVertexArray();gl.bindVertexArray(vao);[[m.p,3,0],[m.n,3,1],[m.u,2,2]].forEach(([d,s,l])=>{const b=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,b);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(d),gl.STATIC_DRAW);gl.enableVertexAttribArray(l);gl.vertexAttribPointer(l,s,gl.FLOAT,false,0,0);});
 const e=gl.createBuffer();gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,e);gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,new Uint16Array(m.ix),gl.STATIC_DRAW);return{vao,count:m.ix.length};}
if(gl){meshes.sphere=upload(sphere());meshes.cube=upload(cube());meshes.sprite=upload(sprite());}
const tex=gl&&gl.createTexture();
function setTexture(src){gl.bindTexture(gl.TEXTURE_2D,tex);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,src);gl.generateMipmap(gl.TEXTURE_2D);
 gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.REPEAT);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.REPEAT);}
function makeTexture(kind){const c=document.createElement('canvas');c.width=c.height=256;const g=c.getContext('2d');
 if(kind==='checker'){for(let y=0;y<8;y++)for(let x=0;x<8;x++){g.fillStyle=(x+y)%2?'#e8e8e8':'#5a6cff';g.fillRect(x*32,y*32,32,32);}}
 else if(kind==='uv'){const d=g.createImageData(256,256);for(let y=0;y<256;y++)for(let x=0;x<256;x++){const i=(y*256+x)*4;d.data[i]=x;d.data[i+1]=255-y;d.data[i+2]=128;d.data[i+3]=255;}g.putImageData(d,0,0);}
 else if(kind==='circle'){const r=g.createRadialGradient(128,128,10,128,128,120);r.addColorStop(0,'rgba(255,200,80,1)');r.addColorStop(.7,'rgba(255,90,60,.6)');r.addColorStop(1,'rgba(255,90,60,0)');g.fillStyle=r;g.fillRect(0,0,256,256);}
 else{g.fillStyle='#fff';g.fillRect(0,0,256,256);}setTexture(c);}
if(gl)makeTexture('checker');
function compile(type,src){const s=gl.createShader(type);gl.shaderSource(s,src);gl.compileShader(s);if(!gl.getShaderParameter(s,gl.COMPILE_STATUS)){const log=gl.getShaderInfoLog(s);gl.deleteShader(s);throw log;}return s;}
let vs=null;
window.ryteSetShader=function(fs,note,error){noteEl.textContent=note||'';if(!gl)return;
 if(error){err.style.display='block';err.textContent=error;return;}
 try{vs=vs||compile(gl.VERTEX_SHADER,VS);const f=compile(gl.FRAGMENT_SHADER,fs);const p=gl.createProgram();gl.attachShader(p,vs);gl.attachShader(p,f);
  gl.bindAttribLocation(p,0,'aPos');gl.bindAttribLocation(p,1,'aNormal');gl.bindAttribLocation(p,2,'aUv');gl.linkProgram(p);
  if(!gl.getProgramParameter(p,gl.LINK_STATUS))throw gl.getProgramInfoLog(p);if(prog)gl.deleteProgram(prog);prog=p;err.style.display='none';}
 catch(e){err.style.display='block';err.textContent=String(e).trim();}};
document.querySelectorAll('[data-mesh]').forEach(b=>b.onclick=()=>{mesh=b.dataset.mesh;document.querySelectorAll('[data-mesh]').forEach(x=>x.classList.toggle('on',x===b));});
document.getElementById('tex').onchange=e=>makeTexture(e.target.value);
document.getElementById('file').onchange=e=>{const f=e.target.files[0];if(!f)return;const im=new Image();im.onload=()=>setTexture(im);im.src=URL.createObjectURL(f);};
document.getElementById('light').onclick=e=>{lightOn=!lightOn;e.target.classList.toggle('on',lightOn);};
document.getElementById('spin').onclick=e=>{spin=!spin;e.target.classList.toggle('on',spin);};
document.getElementById('bg').onchange=e=>{document.body.className=e.target.value==='dark'?'':e.target.value;};
let drag=null;cv.onpointerdown=e=>{drag=[e.clientX,e.clientY];cv.setPointerCapture(e.pointerId);};
cv.onpointermove=e=>{mouse=[e.offsetX*devicePixelRatio,(cv.clientHeight-e.offsetY)*devicePixelRatio,mouse[2],mouse[3]];if(!drag)return;yaw+=(e.clientX-drag[0])*.01;pitch=Math.max(-1.5,Math.min(1.5,pitch+(e.clientY-drag[1])*.01));drag=[e.clientX,e.clientY];};
cv.onpointerup=()=>drag=null;cv.onwheel=e=>{dist=Math.max(1.6,Math.min(10,dist*(e.deltaY>0?1.1:.9)));e.preventDefault();};
let last=performance.now();
function frame(now){requestAnimationFrame(frame);if(!gl)return;const dt=(now-last)/1000;last=now;if(spin)spinT+=dt;
 const w=cv.clientWidth*devicePixelRatio,h=cv.clientHeight*devicePixelRatio;if(cv.width!==w||cv.height!==h){cv.width=w;cv.height=h;}
 gl.viewport(0,0,w,h);gl.clearColor(0,0,0,0);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);if(!prog)return;
 const sprite=mesh==='sprite';gl.enable(gl.BLEND);gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);
 if(sprite){gl.disable(gl.DEPTH_TEST);gl.disable(gl.CULL_FACE);}else{gl.enable(gl.DEPTH_TEST);gl.enable(gl.CULL_FACE);}
 const eye=sprite?[0,0,dist]:[dist*Math.cos(pitch)*Math.sin(yaw),dist*Math.sin(pitch),dist*Math.cos(pitch)*Math.cos(yaw)];
 const model=sprite?new Float32Array([1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]):mul(rotY(spinT*.6),rotX(0));
 const vp=mul(persp(.8,w/Math.max(h,1),.05,50),lookAt(eye));gl.useProgram(prog);
 const U=n=>gl.getUniformLocation(prog,n);gl.uniformMatrix4fv(U('uModel'),false,model);gl.uniformMatrix4fv(U('uViewProj'),false,vp);
 gl.uniform1f(U('iTime'),(now-t0)/1000);gl.uniform3f(U('iResolution'),w,h,1);gl.uniform4f(U('iMouse'),...mouse);
 gl.uniform3f(U('uLightDir'),.5,.8,.6);gl.uniform3f(U('uCameraPos'),...eye);gl.uniform1f(U('uPreviewLight'),lightOn?1:0);
 gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,tex);gl.uniform1i(U('iChannel0'),0);
 const m=meshes[mesh];gl.bindVertexArray(m.vao);gl.drawElements(gl.TRIANGLES,m.count,gl.UNSIGNED_SHORT,0);}
requestAnimationFrame(frame);
</script></body></html>)HTML";

} // namespace

ShaderPreview::ShaderPreview(const QString &filePath, CodeEditorTab *source, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
	, m_source(source)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	m_view = new QWebEngineView(this);
	auto *page = new RyteWeb::WebPage(RyteWeb::previewProfile(), m_view);
	m_view->setPage(page);
	layout->addWidget(m_view);
	m_timer.setSingleShot(true);
	m_timer.setInterval(250);
	connect(&m_timer, &QTimer::timeout, this, &ShaderPreview::push);
	connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
		m_loaded = ok;
		push();
	});
	if (m_source) {
		connect(m_source->editor()->document(), &QTextDocument::contentsChanged, this, [this] { m_timer.start(); });
	}
	m_view->setHtml(QString::fromUtf8(kPage), QUrl(QStringLiteral("ryte-shader-preview:///")));
}

QString ShaderPreview::title() const
{
	return tr("Shader %1").arg(QFileInfo(m_path).fileName());
}

void ShaderPreview::push()
{
	if (!m_loaded) {
		return;
	}
	QString text;
	if (m_source) {
		text = m_source->editor()->toPlainText();
	} else {
		QFile f(m_path);
		if (f.open(QIODevice::ReadOnly)) {
			text = QString::fromUtf8(f.readAll());
		}
	}
	QString note;
	QString error;
	const QString shader = ShaderSource::fragmentShader(text, m_path, &note, &error);
	// JSON-encode the three strings so any shader text is safe inside the script.
	const QByteArray args = QJsonDocument(QJsonObject { { QStringLiteral("s"), shader }, { QStringLiteral("n"), note }, { QStringLiteral("e"), error } })
								.toJson(QJsonDocument::Compact);
	m_view->page()->runJavaScript(QStringLiteral("(a => ryteSetShader(a.s, a.n, a.e))(%1)").arg(QString::fromUtf8(args)));
}
