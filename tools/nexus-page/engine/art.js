'use strict';
/* Draws the page graphics. build.py serves this page and a job list to a headless browser; every piece is drawn as SVG,
   turned into a transparent PNG and posted back. All sizes are for artwork 1920 wide: twice the text column of a Nexus page. */
let T = null; // theme tokens: ink, panel, bone, line, accent, accent2, seed, bead
const FONT = "Bahnschrift, 'Segoe UI', sans-serif";
const warnings = [];
/* ============ GEOMETRY ============ */
let uid=0;
const rgb=h=>[1,3,5].map(i=>parseInt(h.substr(i,2),16));
/* the horizon: straight line that bends over a disc (circle + two fillets), one stroke */
function omega(x0,x1,L,cx,cy,R,f){
  const dy=L-f-cy, dx=Math.sqrt((R+f)**2-dy*dy), k=R/(R+f);
  const lx=cx-dx*k, ty=cy+dy*k, rx=cx+dx*k;
  return {d:`M${x0} ${L}H${cx-dx}A${f} ${f} 0 0 0 ${lx} ${ty}A${R} ${R} 0 ${dy>=0?1:0} 1 ${rx} ${ty}A${f} ${f} 0 0 0 ${cx+dx} ${L}H${x1}`,
          fill:`M${cx-dx} ${L}A${f} ${f} 0 0 0 ${lx} ${ty}A${R} ${R} 0 ${dy>=0?1:0} 1 ${rx} ${ty}A${f} ${f} 0 0 0 ${cx+dx} ${L}Z`, a:cx-dx,b:cx+dx,low:Math.atan2(dy,dx)*180/Math.PI};
}
/* horizontal light falloff around cx */
function falloff(id,x0,x1,cx,peak,end,reach){
  const W=x1-x0, s=[]; for(let i=0;i<=24;i++){const x=x0+W*i/24,t=Math.abs(x-cx)/reach;
    const o=end+(peak-end)*Math.exp(-t*t*1.1); s.push(`<stop offset="${i/24}" stop-color="${mix(T.line,T.bone,Math.exp(-t*2.5))}" stop-opacity="${o.toFixed(3)}"/>`);}
  return `<linearGradient id="${id}" gradientUnits="userSpaceOnUse" x1="${x0}" x2="${x1}" y1="0" y2="0">${s.join('')}</linearGradient>`;
}
function mix(a,b,t){a=rgb(a);b=rgb(b);return '#'+a.map((v,i)=>Math.round(v+(b[i]-v)*t).toString(16).padStart(2,'0')).join('')}
/* the one coloured spot: an ember bead on the rim + accent bleeding along the rim */
function rim(o){ // one tapered crescent, colour blended along its length
  const a0=T.bead, n=44, len=o.len||62; let s='';
  const P=(a,r)=>(o.cx+r*Math.cos(a*Math.PI/180)).toFixed(2)+' '+(o.cy+r*Math.sin(a*Math.PI/180)).toFixed(2);
  for(let i=0;i<n;i++){const u=-1+2*i/n,u2=-1+2*(i+1.3)/n,m=1-Math.abs(u+1/n),e=smooth(0,.55,m);
    const W=q=>o.sw/2+o.sw*.55*Math.pow(1-Math.abs(q),2), H=q=>{const g=a0+q*len;if(o.low==null)return g;const R1=o.low,L1=-180-o.low;return q>0&&len+a0>R1?a0+q*(R1-a0):q<0&&a0-len<L1?a0+q*(a0-L1):g}, a=H(u),b=H(Math.min(1,u2)), w1=W(u),w2=W(Math.min(1,u2)), i0=o.R-o.sw/2;
    s+=`<path d="M${P(a,o.R+w1)}A${o.R} ${o.R} 0 0 1 ${P(b,o.R+w2)}L${P(b,i0)}A${i0} ${i0} 0 0 0 ${P(a,i0)}Z" fill="${mix(mix(T.bone,T.accent,e),'#fff4e6',Math.pow(m,9))}"/>`;}
  return s;
}
function glow(cx,cy,r,op,col){const id='g'+(++uid);return `<radialGradient id="${id}"><stop offset="0" stop-color="${col||T.accent}" stop-opacity="${op}"/><stop offset=".35" stop-color="${col||T.accent}" stop-opacity="${op*.36}"/><stop offset=".7" stop-color="${col||T.accent}" stop-opacity="${op*.07}"/><stop offset="1" stop-color="${col||T.accent}" stop-opacity="0"/></radialGradient><circle cx="${cx}" cy="${cy}" r="${r}" fill="url(#${id})"/>`}
const beadXY=(cx,cy,R)=>{const r=T.bead*Math.PI/180;return [cx+R*Math.cos(r),cy+R*Math.sin(r)]};
function txt(s,x,y,size,o={}){return `<text x="${x}" y="${y}" font-family="${FONT}" font-size="${size}" text-anchor="${o.anchor||'start'}" fill="${o.fill||T.bone}" fill-opacity="${o.op||1}" style="font-variation-settings:'wght' ${o.w||400},'wdth' 100;letter-spacing:${o.ls??.16}em">${s}</text>`}
const svg=(w,h,body)=>`<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}">${body}</svg>`;
/* disc standing on the horizon. returns [under, over] */
function disc(o){
  const m=omega(o.x0,o.x1,o.L,o.cx,o.cy,o.R,o.f), id='l'+(++uid), [bx,by]=beadXY(o.cx,o.cy,o.R);
  const defs=`<defs>${falloff(id,o.x0,o.x1,o.cx,1,o.end??.2,o.reach||700)}</defs>`;
  return defs+(o.noGlow?'':glow(bx,by,o.gr||o.R*.75,.55))+`<path d="${m.fill}" fill="${T.ink}"/>`+
   `<path d="${m.d}" fill="none" stroke="url(#${id})" stroke-width="${o.sw}"/>`+rim({cx:o.cx,cy:o.cy,R:o.R,sw:o.sw,len:o.len,low:m.low})+
   glow(bx,by,o.sw*3.2,.95,'#fff1e2');
}
/* ============ ICONS: circle, line, one ember part. box -30..30 ============ */
const ICON={
 overview:`<path d="M-31 0C-18 -21 18 -21 31 0C18 21 -18 21 -31 0Z"/><circle r="8" class="e"/>`,
 features:`<path d="M0 -31C3 -9 9 -3 31 0C9 3 3 9 0 31C-3 9 -9 3 -31 0C-9 -3 -3 -9 0 -31Z"/>`,
 gallery:`<path d="M-29 -23H29V23H-29Z"/><path d="M-29 14L-9 -5L6 10L15 2L29 14"/><circle cx="14" cy="-10" r="5" class="e"/>`,
 videos:`<path d="M-17 -25L23 0L-17 25Z" class="e"/>`,
 requirements:`<path d="M-27 2L-9 21L27 -19"/>`,
 installation:`<path d="M0 -29V9M-15 -5L0 10L15 -5"/><path d="M-27 10V26H27V10"/>`,
 compatibility:`<circle cx="-11" r="19"/><circle cx="11" r="19"/><path class="e" d="M0 -11A19 19 0 0 1 0 11A19 19 0 0 1 0 -11Z"/>`,
 credits:`<circle cy="-13" r="12"/><path d="M-26 27C-24 0 24 0 26 27"/>`,
 play:`<path d="M-17 -25L23 0L-17 25Z" class="e"/>`,
 out:`<path d="M-16 16L16 -16M-9 -17H17V9"/>`,
 frame:`<circle r="9" class="e"/>`,
 /* motif glyphs */
 ember:`<circle r="9" class="e"/>`,
 husk:`<g class="e"><path d="M-29 -2C-22 -6 -13 -5 -8 2C-15 5 -24 4 -29 -2Z"/><path d="M29 -2C22 -6 13 -5 8 2C15 5 24 4 29 -2Z"/></g>`,
 maiden:`<path d="M0 -32C15 -14 15 12 0 32C-15 12 -15 -14 0 -32Z"/>`,
 mote:`<circle r="22"/><circle r="8" class="e"/>`
};
function icon(n,x,y,s=1,sw=5.5){return `<g transform="translate(${x} ${y}) scale(${s})" fill="none" stroke="${T.bone}" stroke-width="${sw/s}" stroke-linejoin="round" stroke-linecap="round">${ICON[n].replace(/class="e"/g,`fill="${T.accent}" stroke="none"`)}</g>`}
/* ============ RASTER LIGHT ============ */
function noise(seed){seed=seed||1;const p=new Float32Array(65536);let s=seed*7919+13;for(let i=0;i<65536;i++){s=(s*1664525+1013904223)>>>0;s^=s>>>15;p[i]=((s>>>0)%100000)/100000;}
  const h=(x,y)=>p[((x&255)|((y&255)<<8))], sm=t=>t*t*(3-2*t);
  const n=(x,y)=>{const X=Math.floor(x),Y=Math.floor(y),u=sm(x-X),v=sm(y-Y);return (h(X,Y)*(1-u)+h(X+1,Y)*u)*(1-v)+(h(X,Y+1)*(1-u)+h(X+1,Y+1)*u)*v};
  return (x,y,o=4)=>{let a=.5,f=1,t=0,z=0;for(let i=0;i<o;i++){t+=a*n(x*f+i*17.3,y*f+i*9.1);z+=a;a*=.5;f*=2.03;}return t/z}}
function canvas(w,h,fn){const c=document.createElement('canvas');c.width=w;c.height=h;const g=c.getContext('2d'),d=g.createImageData(w,h);let r=99991;
  for(let y=0,i=0;y<h;y++)for(let x=0;x<w;x++,i+=4){const q=fn(x,y);r=(r*1103515245+12345)&0x7fffffff;const dz=(r/0x7fffffff-.5)*2.4;
    d.data[i]=q[0]+dz;d.data[i+1]=q[1]+dz;d.data[i+2]=q[2]+dz;d.data[i+3]=Math.max(0,Math.min(255,q[3]*255+dz*.6));}
  g.putImageData(d,0,0);return c.toDataURL('image/png')}
const smooth=(a,b,x)=>{x=Math.max(0,Math.min(1,(x-a)/(b-a)));return x*x*(3-2*x)};
function corona(w,h,cx,cy,R,k=1){const N=noise(T.seed),A=rgb(T.accent),B=rgb(T.accent2),W=rgb(T.bone),a0=T.bead*Math.PI/180;
  return canvas(w,h,(x,y)=>{const dx=x-cx,dy=y-cy,r=Math.hypot(dx,dy),t=(r-R)/R;if(t<-.02)return[0,0,0,0];
    const th=Math.atan2(dy,dx),c=Math.cos(th),s=Math.sin(th),dir=Math.pow(.5+.5*Math.cos(th-a0),2.2);
    const n1=N(c*3.2+40+t*.35,s*3.2+40+t*.2,5),n2=N(c*11+90,s*11+90+t*.5,3);
    const str=Math.pow(smooth(.28,.86,n1*.72+n2*.28),1.5);
    const near=Math.exp(-t*16)*(.25+.75*dir), mid=Math.exp(-t*(4.6-2.4*dir))*(.10+.62*dir)*(.35+1.1*str), far=Math.exp(-t*1.25)*str*(.13+.30*dir);
    const I=(near*.7+mid*.62+far*.55)*k, wA=Math.min(1,mid*1.25*dir+near*dir*.9), wW=near*dir*.8;
    const col=i=>{let v=B[i]+(A[i]-B[i])*Math.min(1,wA*1.6);return v+(W[i]-v)*Math.min(1,wW)};
    return[col(0),col(1),col(2),Math.min(.96,I)]})}
/* placeholder landscape: ridges in haze. Stands in for the author's screenshot */
function scene(w,h,seed,lx,ly,k0=1){const N=noise(seed),A=rgb(T.accent),B=rgb(T.accent2),K=rgb(T.ink),L=[];
  const ks=[.46,.56,.68,.82,.99];
  for(let l=0;l<5;l++){const a=new Float32Array(w);for(let x=0;x<w;x++){const u=x/w;const n=N(u*(2.2+l*1.1)+l*31,l*7+3,6);const rg=1-Math.abs(2*n-1);a[x]=h*(ks[l]+(.5-rg)*(.42-l*.055)+.05);}L.push(a)}
  return canvas(w,h,(x,y)=>{let l=-1;for(let i=4;i>=0;i--)if(y>L[i][x]){l=i;break}
    const d=Math.hypot((x-lx*w)/w*1.0,(y-ly*h)/h*1.25), g=Math.exp(-d*d*13), g2=Math.exp(-d*d*2.6);
    let c;if(l<0){const cl=N(x/w*3+5,y/h*7,5);c=i=>K[i]*.9+B[i]*(.16+.30*g2+.13*cl*g2)*(1-.35*g)+k0*A[i]*(g*g*.62+g*.10)*(.35+1.1*cl)}
    else{const dep=(y-L[l][x])/h, haze=Math.exp(-dep*7)*.0+smooth(0,.32,dep), k=(1-l/4.6);
      c=i=>K[i]*.75+B[i]*(.05+.21*k*k+haze*.17*k)*(.45+.75*g2)+A[i]*Math.exp(-(y-L[l][x])/h*60)*g*.10*k}
    const v=1-.45*Math.pow(Math.abs(x/w-.5)*2,3);return[c(0)*v,c(1)*v,c(2)*v,1]})}
const img=(u,x,y,w,h,ex='')=>`<image href="${u}" x="${x}" y="${y}" width="${w}" height="${h}" ${ex}/>`;
/* darkness leaking through the opening under a disc */
function spill(a,b,L,h){const id='s'+(++uid),c=(a+b)/2,rx=(b-a)*.5;return `<radialGradient id="${id}" gradientUnits="userSpaceOnUse" cx="0" cy="0" r="1" gradientTransform="translate(${c} ${L-2}) scale(${rx} ${h})"><stop offset="0" stop-color="${T.ink}"/><stop offset=".45" stop-color="${T.ink}" stop-opacity=".72"/><stop offset=".8" stop-color="${T.ink}" stop-opacity=".16"/><stop offset="1" stop-color="${T.ink}" stop-opacity="0"/></radialGradient><rect x="${a}" y="${L-2}" width="${b-a}" height="${h}" fill="url(#${id})"/>`}
Object.assign(ICON, {
  faq: `<path d="M-13 -14C-13 -33 15 -33 15 -13C15 -1 0 -3 0 10"/><circle cy="25" r="5" class="e"/>`,
  changelog: `<circle r="27"/><path d="M0 -15V1L11 8"/>`,
  settings: `<path d="M-29 -13H29M-29 13H29"/><circle cx="11" cy="-13" r="8.5" class="e"/><circle cx="-11" cy="13" r="8.5" class="e"/>`,
  permissions: `<path d="M0 -30L25 -20V-2C25 14 14 25 0 31C-14 25 -25 14 -25 -2V-20Z"/>`,
  support: `<path d="M-28 -23H28V13H3L-12 27V13H-28Z"/>`,
  issues: `<path d="M0 -27L30 25H-30ZM0 -8V6"/><circle cy="15.5" r="3.6" class="e"/>`,
  performance: `<path d="M-26 17A30 30 0 1 1 26 17M0 5L14 -14"/><circle cy="6" r="6" class="e"/>`,
  recommended: `<path d="M-19 -28H19V28L0 13L-19 28Z"/>`,
  languages: `<circle r="27"/><ellipse rx="11.5" ry="27"/><path d="M-27 0H27"/>`,
  process: `<path d="M-18 -16H18M-13 -8L-4 10M13 -8L4 10"/><circle cx="-20" cy="-16" r="8.5" class="e"/><circle cx="20" cy="-16" r="8.5" class="e"/><circle cy="18" r="8.5" class="e"/>`,
  places: `<path d="M0 30C-15 9 -22 1 -22 -9A22 22 0 1 1 22 -9C22 1 15 9 0 30Z"/><circle cy="-9" r="7" class="e"/>`,
  loot: `<path d="M-16 -24H16L30 -6L0 28L-30 -6ZM-30 -6H30"/>`,
  gear: `<path d="${gearPath(8, 20, 29)}"/><circle r="7.5" class="e"/>`,
  blade: `<path d="M0 -32L8 -18V12H-8V-18ZM-18 12H18M0 12V30"/>`,
  leaf: `<path d="M-20 24C-30 -10 0 -30 26 -26C30 2 10 28 -20 24ZM-28 32L8 -8"/>`,
  book: `<path d="M0 -18C-9 -25 -20 -25 -30 -22V20C-20 17 -9 17 0 24C9 17 20 17 30 20V-22C20 -25 9 -25 0 -18ZM0 -18V24"/>`,
});
Object.assign(ICON, {
  lantern: `<path d="M-8 -20A8 8 0 0 1 8 -20M-14 -9L-8 -20H8L14 -9M-18 -9H18M-14 -9V24M14 -9V24M-18 24H18"/><path class="e" d="M0 -3C8 6 8 17 0 17C-8 17 -8 6 0 -3Z"/>`,
  snow: `<path d="M0 0L0 -30M-8 -28L0 -19L8 -28M0 0L26 -15M20 -21L16 -10L28 -7M0 0L26 15M28 7L16 9L20 21M0 0L0 30M8 28L0 19L-8 28M0 0L-26 15M-20 21L-16 10L-28 7M0 0L-26 -15M-28 -7L-16 -10L-20 -21"/><circle r="6.5" class="e"/>`,
});
ICON.creatures = ICON.husk;
function gearPath(n, r, R) {
  let d = '';
  for (let i = 0; i < n; i++) for (const [q, o] of [[r, -.30], [R, -.17], [R, .17], [r, .30]]) {
    const a = (i + o) / n * 2 * Math.PI - Math.PI / 2;
    d += `${d ? 'L' : 'M'}${(q * Math.cos(a)).toFixed(1)} ${(q * Math.sin(a)).toFixed(1)}`;
  }
  return d + 'Z';
}

/* ============ PIECES ============ */
const esc = s => String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
const width = (t, size, ls, w) => {
  const c = width.c || (width.c = document.createElement('canvas').getContext('2d'));
  c.font = `${w} 100px ${FONT}`;
  return (c.measureText(t).width / 100 + ls * (t.length - 1)) * size;
};
/* how far to move lettering of size 1 so that its first letter starts exactly at x */
const inset = (t, w) => { width(t, 1, 0, w); return width.c.measureText(t).actualBoundingBoxLeft / 100; };
/* a line of lettering no wider than max: tightens its spacing first, then shrinks */
function label(name, s, x, y, size, max, o) {
  let ls = o.ls, z = size;
  if (width(s, z, ls, o.w) > max) ls = Math.max(o.ls * .45, ls - (width(s, z, ls, o.w) - max) / z / Math.max(1, s.length - 1));
  if (width(s, z, ls, o.w) > max) z *= max / width(s, z, ls, o.w);
  if (z < size * .72) warnings.push(`${name}: "${s}" is too long to read well on a phone, shorten it`);
  return txt(esc(s), x, y - (size - z) * .3, z, { ...o, ls });
}
const need = (name, n) => { if (!ICON[n]) throw new Error(`there is no icon called "${n}"; use one of ${Object.keys(ICON).join(', ')}`); return n; };
function scrim(w, L, top, o = .9) {
  const id = 'c' + (++uid);
  return `<linearGradient id="${id}" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="${T.ink}" stop-opacity="0"/><stop offset="1" stop-color="${T.ink}" stop-opacity="${o}"/></linearGradient><rect y="${top}" width="${w}" height="${L - top}" fill="url(#${id})"/>`;
}
const cover = (p, w, h, seed, lx, k) => img(p.pic ? p.pic.url : scene(w, h, seed, lx, .36, k), 0, 0, w, h, 'preserveAspectRatio="xMidYMid slice"');
/* light that fades out before the top and left edges of the graphic, where it would be cut off */
const faded = (w, h, body) => ['y2', 'x2'].reduce((b, axis) => {
  const id = 'f' + (++uid), other = axis === 'y2' ? 'x2' : 'y2';
  return `<linearGradient id="${id}g" gradientUnits="userSpaceOnUse" x1="0" y1="0" ${axis}="22" ${other}="0"><stop offset="0" stop-color="#000"/><stop offset="1" stop-color="#fff"/></linearGradient><mask id="${id}" maskUnits="userSpaceOnUse" x="0" y="0" width="${w}" height="${h}"><rect width="${w}" height="${h}" fill="url(#${id}g)"/></mask><g mask="url(#${id})">${b}</g>`;
}, body);
const hash = s => [...s].reduce((h, c) => (h * 31 + c.charCodeAt(0)) % 997, 7);

const PIECE = {
  hero(p) {
    const w = 1920, h = 640, L = 572, shot = !!p.pic;
    const [R, cx, cy, f] = shot ? [104, 1700, L - 58, 24] : [330, 1455, L - 46, 42];
    const m = omega(0, w, L, cx, cy, R, f), max = shot ? 1180 : 900, lines = p.title, n = lines.length;
    if (n > 3) throw new Error('the title can have at most 3 lines');
    const cap = [0, 210, 184, 128][n], unit = lines.map(t => width(t, 1, .1, 300));
    const W = Math.min(max, Math.max(...unit) * cap), size = unit.map(u => Math.min(cap, W / u));
    if (Math.min(...size) < 84) warnings.push(`hero: "${lines[size.indexOf(Math.min(...size))]}" is long, split the title over more lines`);
    const gap = n === 3 ? 38 : 52, tag = p.tagline ? 66 : 0;
    const total = size.reduce((a, s) => a + s * .7, 0) + gap * (n - 1) + (tag ? 64 + tag * .7 : 0);
    let y = (L - total) / 2, out = '';
    size.forEach((s, i) => { y += s * .7; out += txt(esc(lines[i]), 92 + s * inset(lines[i], 300), y, s, { w: 300, ls: .1 }); y += gap; });
    if (tag) out += label(p.name, p.tagline, 92 + tag * inset(p.tagline, 360), y - gap + 64 + tag * .7, tag, width(p.tagline, 60, .015, 360) <= W - size[0] * .1 ? W - size[0] * .1 : max, { w: 360, ls: .015, fill: mix(T.line, T.bone, .35) });
    const id = 'h' + (++uid);
    const back = shot
      ? cover(p, w, L) + `<linearGradient id="${id}"><stop offset="0" stop-color="${T.panel}" stop-opacity=".94"/><stop offset=".5" stop-color="${T.panel}" stop-opacity=".82"/><stop offset=".68" stop-color="${T.panel}" stop-opacity=".7"/><stop offset=".92" stop-color="${T.panel}" stop-opacity=".05"/></linearGradient><rect width="${w}" height="${L}" fill="url(#${id})"/>` + scrim(w, L, 300, .7)
      : `<rect width="${w}" height="${L}" fill="${T.panel}"/>` + img(corona(w, L, cx, cy, R, 1.25), 0, 0, w, L);
    return svg(w, h, `<defs><clipPath id="sky"><path d="M0 0H${w}V${L}H0Z"/></clipPath></defs><g clip-path="url(#sky)">${back}</g>`
      + spill(m.a, m.b, L, shot ? 40 : 64) + disc({ x0: 0, x1: w, L, cx, cy, R, f, sw: 5, reach: 1000, end: .3, gr: shot ? 90 : 210, len: 74 })
      + (shot ? icon(p.icon, cx, cy - 4, 1.45, 5.5) : glow(cx, cy - 118, 190, .13) + icon(p.icon, cx, cy - 118, 2.3, 6)) + out);
  },
  heading(p) {
    const w = 1920, h = 156, L = 136, R = 66, cx = 104, cy = 99, m = omega(0, w, L, cx, cy, R, 15);
    return svg(w, h, spill(m.a, m.b, L, 20) + disc({ x0: 0, x1: w, L, cx, cy, R, f: 15, sw: 5, reach: 760, end: .16, gr: 54, len: 66 })
      + icon(p.icon, cx, cy - 3, 1, 6.5) + label(p.name, p.label, 222, 110, 102, 1660, { w: 420, ls: .17 }));
  },
  sub(p) {
    const w = 1920, h = 130, R = 50, cx = 56, cy = 60;
    return svg(w, h, faded(w, h, glow(...beadXY(cx, cy, R), 36, .4)) + `<circle cx="${cx}" cy="${cy}" r="${R}" fill="${T.ink}" stroke="${T.bone}" stroke-width="4"/>`
      + rim({ cx, cy, R, sw: 4, len: 62 }) + icon(p.icon, cx, cy, .92, 5) + label(p.name, p.label, 134, 91, 88, 1760, { w: 400, ls: .02 }));
  },
  separator() {
    return svg(1920, 72, disc({ x0: 0, x1: 1920, L: 57, R: 20, cx: 960, cy: 46, f: 6, sw: 4, reach: 420, end: 0, gr: 26, len: 80 }));
  },
  end(p) {
    const w = 1920, h = 240, cx = 960, cy = 136, R = 58;
    return svg(w, h, `<defs>${falloff('e', 0, w, cx, 1, 0, 430)}</defs>` + glow(...beadXY(cx, cy, R), 84, .55)
      + `<circle cx="${cx}" cy="${cy}" r="${R}" fill="${T.ink}" stroke="${T.bone}" stroke-width="5"/><path d="M0 ${cy}H${cx - R}M${cx + R} ${cy}H${w}" stroke="url(#e)" stroke-width="4"/>`
      + rim({ cx, cy, R, sw: 5, len: 66 }) + glow(...beadXY(cx, cy, R), 17, .95, '#fff1e2') + icon(p.icon, cx, cy, 1, 5));
  },
  button(p) {
    const w = 620, h = 150, L = 126, R = 42, cx = 532, cy = L - 24;
    return svg(w, h, `<rect width="${w}" height="${L}" fill="${T.panel}"/>` + disc({ x0: 0, x1: w, L, cx, cy, R, f: 10, sw: 5, reach: 420, end: .35, gr: 40, len: 70 })
      + icon('out', cx, cy, .72, 6) + label(p.name, p.label, 38, 84, 56, 425, { w: 430, ls: .09 }));
  },
  video(p) {
    if (p.size === 'half') {
      const w = 944, h = 531, L = 492, R = 70, cx = 118, cy = L - 39, m = omega(0, w, L, cx, cy, R, 16);
      return svg(w, h, cover(p, w, L, hash(p.name), .35 + hash(p.name) % 40 / 100, 1) + scrim(w, L, 210) + spill(m.a, m.b, L, 32)
        + disc({ x0: 0, x1: w, L, cx, cy, R, f: 16, sw: 4, reach: 480, end: .3, gr: 66, len: 68 }) + icon('play', cx + 1, cy, 1, 4)
        + label(p.name, p.label, 224, 460, 60, 680, { w: 420, ls: .08 }));
    }
    const w = 1920, h = 1080, L = 1000, R = 150, cx = 250, cy = L - 84, m = omega(0, w, L, cx, cy, R, 34);
    return svg(w, h, cover(p, w, L, 31, .66, 1) + scrim(w, L, 480) + spill(m.a, m.b, L, 60)
      + disc({ x0: 0, x1: w, L, cx, cy, R, f: 34, sw: 6, reach: 900, end: .3, gr: 130, len: 68 }) + icon('play', cx + 2, cy, 2, 6)
      + label(p.name, p.label, 470, 866, 116, 1390, { w: 400, ls: .12 }) + label(p.name, p.note, 472, 955, 70, 1390, { w: 380, ls: .02, fill: mix(T.line, T.bone, .35) }));
  },
  picture(p) {
    const half = p.size === 'half', side = p.size === 'side', w = half ? 944 : side ? 420 : 1920, s = half ? .82 : side ? .62 : 1;
    const L = half ? 531 : side ? 420 : p.pic ? Math.round(w * Math.min(1.25, p.pic.h / p.pic.w)) : 1080, foot = half ? (p.label ? 92 : 16) : 12;
    const R = 26 * s, cx = w - 92 * s, cy = L - 15 * s;
    const mark = p.pic ? '' : `<text x="${w / 2}" y="${L * .3}" text-anchor="middle" font-family="${FONT}" font-size="${half ? 44 : side ? 30 : 80}" fill="${T.bone}" fill-opacity=".75">Your screenshot</text>`;
    return svg(w, L + foot, cover(p, w, L, hash(p.name), .3 + hash(p.name) % 40 / 100, .6) + mark + scrim(w, L, L - 90 * s, .65)
      + disc({ x0: 0, x1: w, L, cx, cy, R, f: 7 * s, sw: 5 * Math.max(.7, s), reach: w * .5, end: .3, gr: 34 * s, len: 75 })
      + (half && p.label ? label(p.name, p.label, 0, L + 66, 46, 930, { w: 380, ls: .015 }) : ''));
  },
};

/* ============ RUN ============ */
const read = blob => new Promise((ok, no) => { const r = new FileReader(); r.onload = () => ok(r.result); r.onerror = no; r.readAsDataURL(blob); });
const load = src => new Promise((ok, no) => { const i = new Image(); i.onload = () => ok(i); i.onerror = () => no(new Error('the browser cannot open this picture')); i.src = src; });
async function run() {
  const job = await (await fetch('/job')).json();
  T = job.theme;
  if (!document.fonts.check('100px Bahnschrift')) warnings.push('the Bahnschrift font is missing, so the lettering uses another one');
  if (T.glyph && T.glyph.path) ICON.custom = `<path d="${T.glyph.path}"/>`;
  for (const p of job.pieces) {
    try {
      if (p.icon) need(p.name, p.icon);
      if (p.file != null) {
        const url = await read(await (await fetch('/file/' + p.file)).blob()), i = await load(url);
        p.pic = { url, w: i.naturalWidth, h: i.naturalHeight };
        const min = p.type === 'hero' || p.size === 'full' ? 1600 : p.size === 'half' ? 940 : 420;
        if (p.pic.w < min) warnings.push(`${p.name}: the picture is only ${p.pic.w} pixels wide and will look soft, use ${min} or more`);
      }
      const s = PIECE[p.type](p), i = await load('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(s));
      const c = document.createElement('canvas'); c.width = i.naturalWidth; c.height = i.naturalHeight; c.getContext('2d').drawImage(i, 0, 0);
      await fetch('/done/' + p.name, { method: 'POST', body: await new Promise(ok => c.toBlob(ok, 'image/png')) });
    } catch (e) { await fetch('/fail/' + p.name, { method: 'POST', body: String(e.message || e) }); }
  }
  await fetch('/end', { method: 'POST', body: JSON.stringify(warnings) });
}
run().catch(e => fetch('/end', { method: 'POST', body: JSON.stringify(['the drawing page stopped: ' + e]) }));
