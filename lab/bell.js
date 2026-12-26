// Turn a bell profile on a virtual lathe. All artwork (including the relief
// map, canons and clapper) is drawn locally, once per profile / alloy change.
const sculpture = (() => {
  const canvas = document.querySelector('#bell');
  const ctx = canvas.getContext('2d',{willReadFrequently:true});
  const {sin, cos, sqrt, round, abs, PI} = Math;
  const clamp = (v,a,b) => Math.max(a, Math.min(b,v));
  const tilt = .164, cx = 220, shoulder = 87, base = 349;
  const profiles = [
    [[70,15],[73,50],[79,73],[90,88],[104,94],[134,97],[167,101],[202,108],[231,116],[256,125],[287,141],[307,156],[325,167],[338,178],[344,180],[349,179]],
    [[73,12],[76,54],[87,75],[104,84],[134,88],[183,94],[224,103],[263,117],[295,135],[315,150],[332,168],[341,176],[346,176],[349,175]],
    [[64,16],[69,65],[80,99],[99,116],[123,121],[155,122],[210,125],[266,129],[308,133],[330,136],[343,140],[349,140]]
  ];
  let profile = 0;
  function radius(y) {
    const points = profiles[profile];
    let i = 0;
    while (i < points.length-2 && y > points[i+1][0]) ++i;
    const [a,r] = points[i], [b,s] = points[i+1];
    const [prev,p] = points[Math.max(i-1,0)], [next,n] = points[Math.min(i+2,points.length-1)];
    const t = clamp((y-a)/(b-a),0,1);
    return r+(s-r)*t*t*(3-2*t)+(b-a)*t*(1-t)*((s-p)/(b-prev)*(1-t)-(n-r)/(next-a)*t);
  }
  function rings(y) {
    const bands = profile === 2 ? [107,114,126,181,188,245,251,308,314,333,342] :
                                   [94,102,109,139,145,151,263,269,292,300,305,331,337,344];
    let z = 0;
    for (let i=0; i<bands.length; ++i) {
      const t = (y-bands[i])/(i%3===0 ? 3.1 : 1.7);
      if (abs(t)<1) z += (1+cos(PI*t))*(i%3===0 ? 1.02 : .60);
    }
    return z;
  }
  // Unwrapped relief in angle / height coordinates. Its gradient perturbs
  // the surface normals so the engraving takes the same light as the body.
  function relief() {
    const map = document.createElement('canvas');
    map.width=880; map.height=860;
    const c = map.getContext('2d');
    c.setTransform(2,0,0,2,440,0);
    c.strokeStyle=c.fillStyle='#fff'; c.lineWidth=1.45;
    function dot(x,y,r) { c.beginPath(); c.arc(x,y,r,0,2*PI); c.fill(); }
    function circle(r) { c.beginPath(); c.arc(0,0,r,0,2*PI); c.stroke(); }
    function rose(x,y,size,petals) {
      c.save(); c.translate(x,y);
      circle(size+5); circle(size+2); circle(size*.26); dot(0,0,size*.13);
      for (let i=0; i<petals; ++i) {
        c.beginPath(); c.moveTo(0,-size*.28);
        c.bezierCurveTo(-size*.22,-size*.46,-size*.13,-size*.72,0,-size);
        c.bezierCurveTo(size*.13,-size*.72,size*.22,-size*.46,0,-size*.28);
        c.fill(); c.rotate(PI/petals); dot(0,-size*.81,1.35); c.rotate(PI/petals);
      }
      c.restore();
    }
    if (profile===2) {
      for (let j=-3;j<=3;j++) {
        c.fillRect(51*j-1.5,114,3,195);
        for (let row=0;row<4;row++) for(let k=0;k<4;k++) dot(51*j+8+k*11.5,132+row*13,3.6);
      }
      rose(0,270,29,12);
    } else {
      for (let i=-6;i<=6;i++) {
        c.save(); c.translate(32*i,124);
        for (let j=0;j<2;j++) {
          c.scale(-1,1); c.beginPath(); c.moveTo(0,10);
          c.bezierCurveTo(5,-12,18,-9,14,0); c.bezierCurveTo(12,5,6,3,10,-1); c.stroke();
          dot(10,-1,1.6); c.beginPath(); c.moveTo(1,4); c.quadraticCurveTo(8,10,14,6); c.quadraticCurveTo(9,13,1,4); c.fill();
        }
        c.fill(new Path2D('M0 -12Q7 -6 0 4Q-7 -6 0 -12')); c.restore();
      }
      for (let i=-35;i<=35;i++) { dot(i*5,143,1); dot(i*5,296,1.15); }
      for (let i=-12;i<=12;i++) {
        c.save(); c.translate(i*16,281);
        c.fill(new Path2D('M-7 0Q0 0 0 -9Q0 0 7 0Q0 0 0 9Q0 0 -7 0')); c.restore();
      }
      rose(0,204,profile===1?15:22,8);
    }
    return c.getImageData(0,0,880,860).data;
  }
  function draw(alloy, shape) {
    profile=shape;
    const patina=relief(), top=profiles[profile][0][0], lip=radius(base);
    const tint = [[1,.704,.397],[1,.832,.43],[.84,.935,1]][alloy];
    const metal = (x,a=1) => `rgba(${tint.map(v=>round(v*x)).join(',')},${a})`;
    let seed=31991;
    function noise() { seed=(1664525*seed+1013904223)>>>0; return seed/4294967296-.5; }
    function brushed(x1,y1,x2,y2) {
      const g=ctx.createLinearGradient(x1,y1,x2,y2);
      [42,99,244,122,89,57,32,44,103,178,48].forEach((v,i)=>g.addColorStop(i/10,metal(v)));
      return g;
    }
    function ellipse(x,y,w,h,fill) { ctx.beginPath(); ctx.ellipse(x,y,w,h,0,0,2*PI); ctx.fillStyle=fill; ctx.fill(); }
    function ball(x,y,r) {
      const g=ctx.createRadialGradient(x-.45*r,y-.53*r,.02*r,x,y,r*1.1);
      [205,107,65,23,12,78].forEach((v,i)=>g.addColorStop(i/5,metal(v)));
      ellipse(x,y,r,r,g);
    }
    ctx.setTransform(2,0,0,2,cx*2,0); ctx.clearRect(-cx,0,440,430);
    ctx.lineCap='round'; ctx.lineJoin='round';
    // Cast-in handles at the crown.
    for (const side of [-1,1]) {
      ctx.save(); ctx.scale(side,1);
      const path=new Path2D('M5 78L5 49C5 17 45 24 41 49Q39 63 27 78');
      ctx.lineWidth=17; ctx.strokeStyle=brushed(9,65,36,18); ctx.stroke(path);
      ctx.lineWidth=2; ctx.strokeStyle=metal(218,.55); ctx.translate(0,-6); ctx.stroke(path); ctx.restore();
    }
    ctx.fillStyle=brushed(-12,0,12,0); ctx.fillRect(-12,26,24,51);
    for (const [y,r] of [[26,13],[31,14],[63,34],[69,42],[76,51]]) ellipse(0,y,r,6,brushed(-r,0,r,0));
    // The mouth is seen from just below the sound bow.
    ellipse(0,base,lip,lip*tilt+1,brushed(-lip,0,lip,0));
    ellipse(0,base-1,lip*.96,lip*tilt,metal(93));
    ellipse(0,base-2,lip*.932,lip*tilt,'#120f0d');
    const inner=ctx.createLinearGradient(0,base-8,0,base+23);
    inner.addColorStop(.15,'#080706'); inner.addColorStop(1,metal(51));
    ellipse(0,base-3,lip*.9,lip*tilt*.91,inner);
    if (shape!==2) {
      ctx.fillStyle=brushed(-8,0,8,0); ctx.fillRect(-8,310,16,86);
      ellipse(0,394,9,4,brushed(-9,0,9,0)); ball(0,365,shape===1?19:22);
      const shadow=ctx.createLinearGradient(0,337,0,373);
      shadow.addColorStop(0,'#080603'); shadow.addColorStop(1,'#08060300'); ellipse(0,365,shape===1?19:22,shape===1?19:22,shadow);
    }
    const img=ctx.getImageData(0,0,880,860), pixels=img.data;
    const ridges=[];
    for (let y=top-.5; y<=base+.5; y+=.5) ridges[2*y]=radius(y)+rings(y);
    // A combination of broad panels, narrow strip lights and a grazing rim.
    const lobe = t => 1/(1+t*t);
    for (let row=2*top; row<=2*base; ++row) {
      const y=row*.5, r=ridges[row], slope=ridges[row+1]-ridges[row-1];
      const striation = noise()*7+sin(y*.65)*1.4;
      const band = (profile===2 ? y>307 && y<316 : y>291 && y<305) ? .82 : 1;
      for (let col=Math.ceil(-2*r);col<=2*r;col++) {
        const x=col*.5, nx=clamp(x/r,-1,1), z=sqrt(1-nx*nx);
        const theta=Math.asin(nx), vertical=round(2*(y-tilt*r*z));
        const uv=(row*880+round(440+theta*220))*4+3;
        const emboss=patina[uv];
        const dx=(patina[uv+4]-patina[uv-4])*.0016, dy=(patina[uv+3520]-patina[uv-3520])*.0019;
        const u=theta-dx, v=slope+dy;
        const mottling = sin(x*.083+sin(y*.18))*sin(y*.1+sin(x*.14)) + sin(x*.71+y*.68)*sin(x*.47-y*.3)*.41;
        const rough=noise(), grain=noise();
        const a = u+rough*.051+mottling*.012;
        let light = 23 + 32*z + 32*cos(a*3.5+1.9) + 24*lobe((a+.3)*2);
        light += 76*lobe((a+.56)*3.6)+42*lobe((a+.79)*12)+38*lobe((a+.39)*7);
        light += 78*lobe((a-1.04)*7)+112*lobe((a-1.52)*20)+48*lobe((a+1.42)*17);
        light += 13*cos(13*a)+6*cos(22*a)+8*mottling;
        light *= (.94+.28*lobe((y-100)/65)) * band;
        light = light * (.77+.29*v)/sqrt(1+v*v*2.1) + 65*lobe((v-.57)*3) * (.7-.55*nx);
        light += 89*lobe((v-1.17)*9) + (v<-.4 ? -18 : 0) + emboss*.053;
        light += (striation+rough*21+grain*20)*(light*.004+.55);
        if (rough<-.487) light*=.51;
        // Fill any subpixel gaps where a projecting roll turns away.
        const previous = ridges[row-1];
        const before = round(row-1-2*tilt*sqrt(Math.max(0,previous*previous-x*x)));
        const gloss=Math.max(0,light-159)*.62;
        for (let j=Math.min(vertical,before+1); j<=vertical; ++j) {
          const index=(880*j+440+col)*4;
          pixels[index]=light*tint[0]+gloss*.1;
          pixels[index+1]=light*tint[1]+gloss*.43;
          pixels[index+2]=light*tint[2]+gloss*.8;
          pixels[index+3]=255;
        }
      }
    }
    ctx.putImageData(img,0,0);
  }
  function marker(height,angle) {
    const y=shoulder+height*(base-shoulder), r=radius(y), theta=angle*PI/180;
    return [(cx+r*sin(theta))/440,(y-tilt*r*cos(theta))/430];
  }
  function location(clientX,clientY) {
    const rect=canvas.getBoundingClientRect(), scale=Math.min(rect.width/440,rect.height/430);
    const x=(clientX-rect.left-rect.width/2)/scale, v=(clientY-rect.top-rect.height/2)/scale+215;
    let y=v;
    for(let i=0;i<7;i++) y=v+tilt*sqrt(Math.max(0,radius(y)**2-x*x));
    if(y<16 || y>base+45 || abs(x)>radius(y)+3) return null;
    return [round(clamp((y-shoulder)/(base-shoulder),.2,1)*100)/100,round(Math.asin(clamp(x/radius(y),-1,1))*180/PI)];
  }
  return {draw,marker,location};
})();
