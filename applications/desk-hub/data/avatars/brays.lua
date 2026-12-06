-- Name: Sir Brays-a-Lot
-- A noble, stubborn, loud-braying desk donkey with giant ears and strong opinions.
local moves={
  {"trot",30,"Clip-clop, good day!"},
  {"bray",44,"HEEE..."},
  {"stubborn",36,"Nope. Not moving."},
  {"carrot",52,"Almost... got it..."},
  {"buck",36,"Watch the hooves!"},
  {"joust",44,"For honor! ...and oats!"},
  {"fly",40,"Buzz off, tiny beast!"},
  {"roll",40,"Ah, sweet desk dust!"},
  {"stare",32,"Need a noble steed?"},
  {"snooze",36,"Off duty... zzz"},
}
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function clamp(n,a,b) return math.max(a,math.min(b,n)) end

local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText,moodAlt=false,nil,nil,0
local moodMap={
  cheer={{"joust",44,"For honor! ...and oats!"},{"bray",40,"HEEE-HAAAWW!!"}},
  rain={{"stubborn",36,"Nope. Rainy."},{"stare",32,"Wet hooves..."}},
  hurry={{"joust",44,"Gallop speed!"},{"trot",30,"Clip-clop! Hurry!"}},
  alert={{"bray",44,"HEEE..."},{"buck",34,"Watch the hooves!"}},
  sleep={{"snooze",40,"Off duty... zzz"}},
}
local embedSkip={carrot=true,roll=true,fly=true}
local ambKeep={trot=true,stare=true,stubborn=true,joust=true}
local x,target,vx,yaw=42,56,0,1
local stride,lift,neckUp,jaw=0,0,0,0
local buckAmt,earDroop,hasCarrot=0,0,false
local NOTE={"00110","00101","00100","11100","11100"}
local BANG={"11","11","11","00","11"}
local SPARK={"010","111","010"}
local ZZZ={"1111","0010","0100","1111"}

local function choose(name,frames,label,dest)
  action,duration,caption,age=name,frames,label,0
  target=dest or x
  hasCarrot=(name=="carrot")
end

local function pickMood(m)
  local list=moodMap[m]
  moodAlt=moodAlt+1
  return list[(moodAlt-1)%#list+1]
end

local function set_mood(m,text)
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("snooze",140,text or "Off duty...",50)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then calm=false; pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=pickMood(m)
    local dest=mm[1]=="joust" and (x<46 and 56 or 34) or 46
    choose(mm[1],mm[2],text or mm[3],dest)
  else
    for _,mv in ipairs(moves) do if mv[1]==m then calm=false; pinned=nil; pinText=text; choose(m,80,text or mv[3],x); return end end
  end
end

local function update(e,ctx)
  if e~="tick" then return end
  ctx=ctx or {}
  frame,age=frame+1,age+1
  if age>=duration then
    if pinned and moodMap[pinned] then
      local mm=pickMood(pinned)
      local dest=ctx.focus_x and clamp(ctx.focus_x,26,58) or (mm[1]=="joust" and (x<46 and 56 or 34) or 46)
      choose(mm[1],mm[2],pinText or mm[3],dest)
    elseif calm and action~="snooze" then
      choose("snooze",140,"Off duty...",ctx.focus_x and clamp(ctx.focus_x,26,58) or 50)
    else
      local m
      for _=1,#moves do
        visit=visit%#moves+1
        m=moves[visit]
        if (not ctx.ambient or ambKeep[m[1]]) and (not ctx.embedded or not embedSkip[m[1]]) then break end
      end
      local dest=ctx.focus_x and clamp(ctx.focus_x,26,58) or x
      if not ctx.focus_x then
        if m[1]=="trot" then dest=x<46 and 58 or 32
        elseif m[1]=="carrot" then dest=54
        elseif m[1]=="joust" then dest=x<46 and 56 or 34
        elseif m[1]=="bray" or m[1]=="stubborn" or m[1]=="buck"
          or m[1]=="fly" or m[1]=="roll" or m[1]=="stare" or m[1]=="snooze" then dest=46 end
      end
      choose(m[1],m[2],m[3],dest)
    end
  end
  if ctx.focus_x and action~="stubborn" then
    target=clamp(ctx.focus_x,26,58)
  end

  if action=="bray" then
    if age==11 then caption="HEEE-HAAAWW!!" end
  elseif action=="carrot" then
    if age==32 then hasCarrot=false; caption="MUNCH! Victory!" end
  elseif action=="joust" then
    if age==34 then caption="Ahem. Gallant stop." end
  end

  local delta=target-x
  local spd=action=="joust" and 2.2
    or action=="carrot" and (hasCarrot and 1.25 or 0.4)
    or action=="stubborn" and 0
    or 1.1
  local wantVx=clamp(delta*0.2,-spd,spd)
  if action=="carrot" and hasCarrot then
    wantVx=1.15
  end
  vx=vx+(wantVx-vx)*0.28
  x=clamp(x+vx,22,58)
  stride=stride+abs(vx)*0.58

  local face=abs(target-x)>1.5 and (target>x and 1 or -1) or yaw
  if ctx.focus_x and abs(ctx.focus_x-x)>6 and action~="snooze" then face=ctx.focus_x>x and 1 or -1
  elseif action=="stare" then face=0
  elseif action=="bray" then face=x<50 and 1 or -1
  elseif action=="carrot" or action=="stubborn" or action=="fly" then face=1
  elseif action=="buck" or action=="snooze" then face=1 end
  yaw=yaw+(face-yaw)*0.26

  local wantLift=action=="joust" and 2.5*abs(sin(stride*1.2))
    or (action=="carrot" and age>=28 and age<=35) and 4*sin((age-28)*pi/7)
    or (action=="bray" and age>=11 and age<36) and 1.2*abs(sin(frame*0.8))
    or 0
  lift=lift+(wantLift-lift)*0.38

  local wantNeck=action=="bray" and (age<11 and 0.4 or 1.0)
    or action=="buck" and -0.7
    or action=="stubborn" and -0.2
    or 0
  neckUp=neckUp+(wantNeck-neckUp)*0.28

  local wantJaw=action=="bray" and (age>=11 and age<38 and (0.8+0.2*sin(frame*0.95)) or 0)
    or (action=="carrot" and age>=26 and age<=44) and (0.55*abs(sin(frame*0.85)))
    or 0
  jaw=jaw+(wantJaw-jaw)*0.38

  local wantBuck=action=="buck" and (age>=8 and age<=28 and sin((age-8)*pi/20) or 0) or 0
  buckAmt=buckAmt+(wantBuck-buckAmt)*0.42

  local wantDroop=(action=="stubborn" or action=="snooze") and 1
    or (action=="buck" and buckAmt>0.3) and 0.8
    or 0
  earDroop=earDroop+(wantDroop-earDroop)*0.25
end

local function draw_into(grid,opts)
  opts=opts or {}
  local rows=#grid
  local cols=opts.cols or #grid[1]
  local ground=opts.ground or (rows-6)

  local function span(y,a,b,ink)
    y,a,b=round(y),math.max(1,round(a)),math.min(cols,round(b))
    if grid[y] and a<=b then
      grid[y]=grid[y]:sub(1,a-1)..string.rep(ink or "1",b-a+1)..grid[y]:sub(b+1)
    end
  end
  local function rect(x1,y1,x2,y2,ink)
    for y=round(y1),round(y2) do span(y,x1,x2,ink) end
  end
  local function oval(cx,cy,rx,ry,ink)
    if rx<0.4 or ry<0.4 then return end
    for y=math.ceil(cy-ry),math.floor(cy+ry) do
      local dx=rx*math.sqrt(math.max(0,1-((y-cy)/ry)^2))
      span(y,cx-dx,cx+dx,ink)
    end
  end
  local function tri(ax,ay,bx,by,cx,cy,ink)
    if ay>by then ax,bx,ay,by=bx,ax,by,ay end
    if by>cy then bx,cx,by,cy=cx,bx,cy,by end
    if ay>by then ax,bx,ay,by=bx,ax,by,ay end
    for y=math.ceil(ay),math.floor(cy) do
      local a=ax+(cx-ax)*(y-ay)/math.max(0.01,cy-ay)
      local b=y<by and ax+(bx-ax)*(y-ay)/math.max(0.01,by-ay)
        or bx+(cx-bx)*(y-by)/math.max(0.01,cy-by)
      span(y,math.min(a,b),math.max(a,b),ink)
    end
  end
  local function seg(x1,y1,x2,y2,w,ink)
    local n=math.max(abs(x2-x1),abs(y2-y1),1)
    for i=0,n do
      local u=i/n
      local px,py=x1+(x2-x1)*u,y1+(y2-y1)*u
      span(py,px-w,px+w,ink)
    end
  end
  local function stamp(px,py,shape)
    px,py=round(px),round(py)
    for i,line in ipairs(shape) do
      local y=py+i-1
      if y>=1 and y<=rows then
        for j=1,#line do
          if line:sub(j,j)=="1" then span(y,px+j-1,px+j-1) end
        end
      end
    end
  end

  local function drawEar(ox,oy,dx,dy)
    local steps=8
    for i=1,steps do
      local u=i/steps
      local px=ox+dx*u
      local py=oy+dy*u
      local r=1.2+sin(u*pi)*1.4
      oval(px,py,r,r)
    end
    seg(ox+dx*0.22,oy+dy*0.22,ox+dx*0.76,oy+dy*0.76,0,"0")
  end

  if not opts.no_floor then span(ground,1,cols) end

  local dir=yaw>=0 and 1 or -1
  local jitter=(action=="bray" and age>=11 and age<38) and sin(frame*2.4)*1.1 or 0
  local bx=x+jitter
  local footY=ground-1-lift

  if action=="roll" then
    local ry=ground-7
    local wobble=sin(frame*0.45)*2.5
    oval(bx,ry,12.5,6.2)
    oval(bx,ry-1.5,7.5,3.2,"0")
    for i=-1,1,2 do
      for j=-1,1,2 do
        local kick=sin(frame*0.75+i*1.7+j)*3.5
        local lx=bx+i*7+j*2.5
        local tx=lx+i*2+wobble*0.5
        local ty=ry-12+kick
        seg(lx,ry-4,tx,ty,1.0)
        rect(tx-1.6,ty-2,tx+1.6,ty)
      end
    end
    local hx=bx+12
    local hy=ry+1
    drawEar(hx-1,hy-3,-4,-9+sin(frame*0.5)*2)
    drawEar(hx+2,hy-2,8,-5+cos(frame*0.5)*2)
    oval(hx,hy,5.5,4.8)
    oval(hx+3.5,hy+1.5,3.2,2.8)
    oval(hx+3.5,hy+1.5,2.2,1.9,"0")
    span(hy-1,hx-1.5,hx+1.5,"0"); span(hy-2,hx-0.5,hx+0.5,"0")
    for i=-1,1,2 do
      local p=(frame+i*5)%12
      oval(bx+i*(14+p*0.7),ground-2-p*0.4,math.max(0.8,2.2-p*0.14),math.max(0.7,1.8-p*0.12))
    end
  elseif abs(yaw)<0.4 then
    local bodyY=footY-11
    for d=-1,1,2 do
      seg(bx+d*3.8,bodyY+5,bx+d*4.2,footY-1,1.3)
      rect(bx+d*4.2-2,footY-2,bx+d*4.2+2,footY)
    end
    oval(bx,bodyY,8.5,7.2)
    oval(bx,bodyY+1.5,4.5,4.2,"0")
    local hx,hy=bx,bodyY-9.5
    local flap=sin(frame*0.35)*3.5
    drawEar(hx-4.5,hy-3,-11,-8+flap)
    drawEar(hx+4.5,hy-3,11,-8-flap)
    tri(hx-2,hy-5,hx,hy-10,hx+2,hy-5)
    oval(hx,hy,6.5,5.5)
    oval(hx,hy+4.2,5.0,3.8)
    oval(hx,hy+4.2,3.8,2.8,"0")
    span(hy+3,hx-2,hx-1.5); span(hy+3,hx+1.5,hx+2)
    span(hy+5.2,hx-2.8,hx+2.8)
    rect(hx-1.5,hy+5.3,hx-0.4,hy+6.3,"0")
    rect(hx+0.4,hy+5.3,hx+1.5,hy+6.3,"0")
    local blink=frame%47<2
    for d=-1,1,2 do
      local ex=hx+d*3.0
      if blink then span(hy-1,ex-1.4,ex+1.4,"0")
      else oval(ex,hy-1,1.7,1.9,"0"); span(hy-1,ex,ex) end
    end
  else
    local snoozing=action=="snooze"
    local stub=action=="stubborn"
    local bodyY=snoozing and (ground-6) or (footY-12.5-buckAmt*2.5)
    local bodyRx=11.5
    local bodyRy=snoozing and 5.8 or 6.4

    local tailX=bx-dir*(bodyRx-1)
    local tailY=bodyY-1.5-buckAmt*3
    local swat=action=="fly" and (sin(frame*1.1)*9) or (sin(frame*0.3)*3)
    local tipX=tailX-dir*7+swat*0.4
    local tipY=tailY+8-abs(swat)*0.6
    seg(tailX,tailY,tipX,tipY,0.6)
    oval(tipX,tipY+1,2.2,1.8)

    if not snoozing then
      for j=0,1 do
        local hx0=bx-dir*(7.5+j*2.2)
        if buckAmt>0.1 then
          local kx=hx0-dir*(6+buckAmt*9)+j*2
          local ky=bodyY+2-buckAmt*(11+j*3)
          seg(hx0,bodyY+2,kx,ky,1.2)
          rect(kx-1.8,ky-1.5,kx+1.8,ky+1)
        else
          local step=abs(vx)>0.15 and sin(stride+j*pi)*3.4 or 0
          local brake=stub and (-dir*3.5) or 0
          local fx=hx0+step+brake
          local fy=footY-math.max(0,step*0.6)
          seg(hx0,bodyY+4,fx,fy-1,1.2)
          rect(fx-1.7,fy-2,fx+1.7,fy)
        end
      end
      for j=0,1 do
        local fx0=bx+dir*(6.5+j*2.2)
        local step=abs(vx)>0.15 and sin(stride+(j+0.5)*pi)*3.4 or 0
        local brake=stub and (dir*5.5) or 0
        local fx=fx0+step+brake
        local fy=footY-math.max(0,step*0.6)+(buckAmt*1.5)
        seg(fx0,bodyY+4,fx,fy-1,1.2)
        rect(fx-1.7,fy-2,fx+1.7,fy)
      end
    end

    oval(bx,bodyY,bodyRx,bodyRy)
    oval(bx,bodyY+2.5,bodyRx*0.58,bodyRy*0.42,"0")

    local nx0=bx+dir*8
    local ny0=bodyY-2.5
    local leanBack=stub and (-dir*3.5) or 0
    local hx=nx0+dir*(4.5-neckUp*1.5)+leanBack
    local hy=ny0-7.5-neckUp*4.5+(snoozing and 3 or 0)+(buckAmt*4)
    seg(nx0,ny0,hx,hy,3.4)
    for i=1,4 do
      local u=i/5
      local mx=nx0+(hx-nx0)*u-dir*2.8
      local my=ny0+(hy-ny0)*u-1
      tri(mx,my-1,mx-dir*3.2,my-3.2,mx,my+1.5)
    end

    local earFly=action=="fly" and sin(frame*1.2)*4 or 0
    local ex0=hx-dir*1.5
    local ey0=hy-3.5
    if earDroop>0.4 then
      drawEar(ex0,ey0,-dir*11,2+earDroop*2)
      drawEar(ex0+dir*2,ey0,-dir*8,-4)
    else
      drawEar(ex0,ey0,-dir*4.5+earFly,-11.5)
      drawEar(ex0+dir*2.5,ey0,dir*1.5-earFly,-12)
    end

    oval(hx,hy,5.6,4.8)
    local muzX=hx+dir*6.5
    local muzY=hy+1.5-neckUp*2.2
    oval(muzX,muzY-jaw*1.8,4.6,3.2)
    oval(muzX+dir*0.4,muzY-jaw*1.8,3.4,2.1,"0")
    span(muzY-1-jaw*1.8,muzX+dir*2,muzX+dir*2)
    if jaw>0.15 then
      local jy=muzY+2.4+jaw*3.2
      oval(muzX-dir*0.5,jy,3.8,1.8)
      oval(muzX-dir*0.5,jy,2.5,0.9,"0")
      span(muzY+1.2-jaw*1.2,muzX-dir*1,muzX+dir*2.2,"0")
      span(jy-1.2,muzX-dir*1,muzX+dir*1.8,"0")
    end

    local ex=hx+dir*1.8
    local ey=hy-1.2
    local blink=snoozing or frame%46<2
    local happy=(action=="carrot" and not hasCarrot)
    if blink then
      span(ey,ex-1.5,ex+1.5,"0")
    elseif happy then
      span(ey,ex-1.5,ex+1.5,"0"); span(ey-1,ex-0.5,ex+0.5,"0")
    else
      local er=(action=="bray" and age>=11) and 2.1 or 1.6
      oval(ex,ey,er,er,"0")
      local lx=action=="fly" and (sin(frame*0.6)*0.8) or dir*0.6
      span(ey,ex+lx,ex+lx)
      if stub then span(ey-1.8,ex-2,ex+2) end
    end

    if action=="joust" then
      local helmX=hx+dir*0.5
      local helmY=hy-5.2
      oval(helmX,helmY,4.5,3.2)
      span(helmY,helmX-2,helmX+3.5,"0")
      local pw=sin(frame*0.8)*2
      tri(helmX,helmY-3,helmX-dir*8,helmY-7+pw,helmX-dir*4,helmY-1+pw)
      seg(bx+dir*6,bodyY-1,bx+dir*21,bodyY-3,0.6)
      tri(bx+dir*21,bodyY-5,bx+dir*25,bodyY-3,bx+dir*21,bodyY-1)
    end

    if action=="bray" and age>=11 and age<38 then
      for r=1,3 do
        local rad=5+((age*2+r*6)%14)
        for k=-3,3 do
          local a=k*0.18
          local sx=muzX+dir*(3+cos(a)*rad)
          local sy=math.max(opts.no_sky and 17 or 1,muzY+sin(a)*rad)
          span(sy,sx,sx+1)
        end
      end
      local np=(age*1.4)%18
      stamp(muzX+dir*(7+np*0.6),math.max(opts.no_sky and 17 or 1,muzY-7-np*0.3),NOTE)
      if frame%4<2 then stamp(hx-dir*10,math.max(opts.no_sky and 13 or 1,hy-14),BANG) end
    elseif action=="stubborn" then
      if frame%8<5 then
        oval(bx+dir*16,ground-2,2,1.3)
        stamp(hy-15<2 and hx+11 or hx,math.max(2,hy-15<2 and hy-6 or hy-15),BANG)
      end
    elseif action=="carrot" then
      if hasCarrot then
        local close=clamp(age-24,0,8)*1.1
        local cx=clamp(muzX+13-close,44,74)
        local cy=muzY+sin(frame*0.4)*1.8
        local sy=opts.no_sky and 18 or 2
        seg(cx-10,sy,cx,sy+4,0.5)
        seg(cx,sy+4,cx,cy-4,0)
        tri(cx-2.5,cy-4,cx+2.5,cy-4,cx,cy+5)
        span(cy-2,cx-1,cx+1,"0"); span(cy+1,cx-0.5,cx+0.5,"0")
        seg(cx,cy-4,cx-2,cy-7,0); seg(cx,cy-4,cx+2,cy-7,0)
      elseif age<46 then
        stamp(muzX+3,math.max(opts.no_sky and 18 or 1,muzY-8),SPARK)
        stamp(muzX+9,math.max(opts.no_sky and 18 or 1,muzY-3),SPARK)
      end
    elseif action=="buck" and buckAmt>0.4 then
      stamp(bx-dir*22,bodyY-10,SPARK)
      stamp(bx-dir*18,bodyY-16,BANG)
    elseif action=="fly" then
      local fx=muzX+6+sin(frame*0.55)*7
      local fy=hy-5+cos(frame*0.75)*5
      oval(fx,fy,1.1,1.1)
      span(fy-1,fx-2,fx-1); span(fy-1,fx+1,fx+2)
    elseif snoozing then
      stamp(hx+10,hy-10-(frame%16)*0.4,ZZZ)
    end
  end

  return grid
end
local function draw(opts)
  opts=opts or {}
  local cols,scale=opts.cols or 100,opts.scale or 4
  local x0,y0=opts.x or 0,opts.y or 24
  local rows=opts.rows or math.min(60,(hub.height-y0-20)//scale)
  local grid={}
  for i=1,rows do grid[i]=string.rep("0",cols) end
  draw_into(grid,opts)
  return {type="grid",x=x0,y=y0,cols=cols,rows=rows,scale=scale,cells=table.concat(grid)}
end
local function view()
  return {
    draw(),
    {text="SIR BRAYS-A-LOT",x=8,y=2},
    {text=caption,x=140,y=2,width=hub.width-148,align="right"},
  }
end
return {
  name="Sir Brays-a-Lot",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return pinText or caption end,
  render=function(e) update(e); return view() end,
}
