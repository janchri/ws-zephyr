-- Name: Mochi
-- A liquid chaos desk cat: mug-knocking, cucumber launches, laser dots and loaf mode.
local moves={
  {"prowl",30,"Patrolling the desk"},
  {"mug",58,"Nice mug you got..."},
  {"cucumber",44,"Just vibing..."},
  {"laser",50,"GET THE DOT!!"},
  {"stretch",32,"Biiiig stretch!"},
  {"box",44,"If I fits, I sits."},
  {"zoomies",44,"3 AM zoomies!!"},
  {"tail",36,"Wait... who's there?!"},
  {"knead",34,"Making biscuits..."},
  {"loaf",38,"Maximum loaf... zzz"},
}
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function clamp(n,a,b) return math.max(a,math.min(b,n)) end

local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText,moodAlt=false,nil,nil,0
local moodMap={
  cheer={{"knead",34,"Making biscuits..."},{"stretch",32,"Biiiig stretch!"}},
  rain={{"loaf",38,"Staying dry..."},{"stretch",30,"Wet paws..."}},
  hurry={{"zoomies",42,"3 AM zoomies!!"},{"prowl",28,"On the move!"}},
  alert={{"zoomies",36,"Whoa!! Move!!"},{"tail",32,"Wait... who's there?!"}},
  sleep={{"loaf",40,"Maximum loaf... zzz"}},
}
local embedSkip={mug=true,cucumber=true,box=true,laser=true}
local ambKeep={prowl=true,stretch=true,knead=true,tail=true,zoomies=true}
local x,target,vx,yaw=42,58,0,1
local lift,stride,arch,tailPuff=0,0,0,0
local mugX,mugY,mugFall=76,0,false
local laserX,laserY=74,30
local inBox,boxX=false,30
local BANG={"11","11","11","00","11"}
local SPARK={"010","111","010"}
local ZZZ={"1111","0010","0100","1111"}
local HEART={"01010","11111","11111","01110","00100"}

local function choose(name,frames,label,dest)
  action,duration,caption,age=name,frames,label,0
  target=dest or x
  inBox=false
  if name=="mug" then
    mugX=76; mugY=0; mugFall=false; target=60
  elseif name=="cucumber" then
    target=56
  elseif name=="box" then
    boxX=30; target=boxX
  elseif name=="zoomies" then
    target=80
  end
end

local function pickMood(m)
  local list=moodMap[m]
  moodAlt=moodAlt+1
  return list[(moodAlt-1)%#list+1]
end

local function set_mood(m,text)
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("loaf",140,text or "Calm loaf...",50)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then calm=false; pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=pickMood(m)
    choose(mm[1],mm[2],text or mm[3],(mm[1]=="knead" or mm[1]=="loaf") and 50 or x)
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
      local dest=ctx.focus_x and clamp(ctx.focus_x,20,64) or ((mm[1]=="knead" or mm[1]=="loaf") and 50 or x)
      choose(mm[1],mm[2],pinText or mm[3],dest)
    elseif calm and action~="loaf" then
      choose("loaf",140,"Calm loaf...",ctx.focus_x and clamp(ctx.focus_x,20,64) or 50)
    else
      local m
      for _=1,#moves do
        visit=visit%#moves+1
        m=moves[visit]
        if (not ctx.ambient or ambKeep[m[1]]) and (not ctx.embedded or not embedSkip[m[1]]) then break end
      end
      local dest=ctx.focus_x and clamp(ctx.focus_x,20,64) or x
      if not ctx.focus_x then
        if m[1]=="prowl" then dest=x<48 and 64 or 30
        elseif m[1]=="stretch" or m[1]=="knead" or m[1]=="loaf" or m[1]=="tail" then dest=50 end
      end
      choose(m[1],m[2],m[3],dest)
    end
  end
  if ctx.focus_x and not inBox and action~="mug" and action~="laser" then
    target=clamp(ctx.focus_x,20,64)
  end

  -- Story beats
  if action=="mug" then
    if age==18 then caption="*tap* ... *tap*"
    elseif age>=20 and age<34 then
      mugX=76+(age-20)*1.3
    elseif age==34 then
      mugFall=true; caption="*CRASH!* Gravity works."
    end
    if mugFall then mugY=mugY+2.4; mugX=mugX+0.7 end
  elseif action=="cucumber" then
    if age==13 then caption="WAIT... WHAT IS THAT?!"
    elseif age==19 then caption="AAAHH!! GREEN THING!!" end
  elseif action=="laser" then
    laserX=44+22*sin(age*0.21)
    laserY=28+10*cos(age*0.33)
    target=clamp(laserX,18,64)
  elseif action=="box" then
    if not inBox and abs(x-boxX)<5 then
      inBox=true; x=boxX; vx=0
    end
  elseif action=="zoomies" then
    if age==15 then target=22
    elseif age==30 then target=64 end
  end

  if inBox then
    x=boxX; vx=0
  else
    local delta=target-x
    local spd=action=="laser" and 2.5
      or action=="zoomies" and 2.6
      or action=="box" and 1.7
      or 1.15
    local wantVx=clamp(delta*0.22,-spd,spd)
    vx=vx+(wantVx-vx)*0.3
    x=clamp(x+vx,18,64)
    stride=stride+abs(vx)*0.6
  end

  local face=abs(target-x)>1.5 and (target>x and 1 or -1) or yaw
  if ctx.focus_x and abs(ctx.focus_x-x)>6 and action~="loaf" then face=ctx.focus_x>x and 1 or -1
  elseif action=="mug" and age>=12 then face=0
  elseif action=="cucumber" then face=age<13 and 1 or -1
  elseif action=="box" or action=="knead" or action=="loaf" then face=0
  elseif action=="tail" then face=sin(frame*0.55)>=0 and 1 or -1
  elseif action=="stretch" then face=1 end
  yaw=yaw+(face-yaw)*0.28

  local wantLift=0
  if action=="cucumber" and age>=18 and age<=36 then
    wantLift=9.5*sin((age-18)*pi/18)
  elseif action=="laser" and laserY<24 and abs(x-laserX)<14 then
    wantLift=8.5*abs(sin(frame*0.5))
  elseif action=="zoomies" then
    wantLift=4.5*abs(sin(frame*0.55))
  elseif action=="box" and not inBox and abs(x-boxX)<16 then
    wantLift=11*sin(clamp((16-abs(x-boxX))/16,0,1)*pi)
  elseif action=="tail" then
    wantLift=2.5*abs(sin(frame*0.55))
  end
  lift=lift+(wantLift-lift)*0.42

  local wantArch=(action=="cucumber" and age>=13 and age<=38) and 1
    or action=="zoomies" and 0.75
    or 0
  arch=arch+(wantArch-arch)*0.32

  local wantPuff=(action=="cucumber" and age>=13) and 1 or 0
  tailPuff=tailPuff+(wantPuff-tailPuff)*0.35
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

  local function drawHead(hx,hy,faceYaw,mood)
    -- Pointy cat ears with tiny white inner triangle
    for d=-1,1,2 do
      local ex=hx+d*4
      tri(ex-2.5,hy-3,ex+d*1.5,hy-10.5,ex+2.5,hy-3)
      tri(ex-1,hy-4,ex+d*0.8,hy-7.8,ex+1,hy-4,"0")
    end
    oval(hx,hy,6.8,5.6)
    -- Crisp cheek whiskers!
    for d=-1,1,2 do
      span(hy+1,hx+d*6.5,hx+d*9.5)
      span(hy+2.5,hx+d*6.5,hx+d*9)
    end
    -- Expressive cat eyes
    local blink=action=="loaf" or frame%48<2
    local happy=mood=="happy"
    local wide=mood=="wide"
    for d=-1,1,2 do
      if d*faceYaw>-0.65 then
        local ex=hx+d*2.7+faceYaw*1.5
        local ey=hy-0.8
        if blink then
          span(ey,ex-1.5,ex+1.5,"0")
        elseif happy then
          span(ey,ex-1.6,ex+1.6,"0"); span(ey-1,ex-0.6,ex+0.6,"0")
        else
          local er=wide and 2.3 or 1.8
          oval(ex,ey,er,er,"0")
          local lx=mood=="deadpan" and 0 or faceYaw*0.7
          if wide then span(ey,ex,ex) else seg(ex+lx,ey-1,ex+lx,ey+1,0) end
          if mood=="deadpan" then span(ey-1.8,ex-2,ex+2) end
        end
      end
    end
    -- Cute tiny cat ":3" mouth
    local mx=hx+faceYaw*1.6
    span(hy+2.2,mx-0.5,mx+0.5,"0")
    if wide then oval(mx,hy+3.4,1.3,1.1,"0")
    else
      span(hy+3,mx-1.8,mx-0.5,"0"); span(hy+3,mx+0.5,mx+1.8,"0")
    end
  end

  local function drawTail(ox,oy,tdir,puffed)
    local segs=13
    for i=1,segs do
      local u=i/segs
      local tx=ox+tdir*(u*13+sin(u*pi)*3)
      local ty=oy-u*12+sin(frame*0.32-u*4)*2.8*u
      if puffed>0.3 then
        tx=ox+tdir*u*10+sin(frame*1.4+i)*1.2
        ty=oy-u*15
      end
      local r=1.1+puffed*2.1*sin(u*pi)
      oval(tx,ty,r,r)
    end
  end

  local function drawBox(bx)
    local top=ground-10
    rect(bx-9,top,bx+9,ground-1)
    rect(bx-7,top+2,bx+7,ground-2,"0")
    -- Cardboard side flaps
    seg(bx-9,top,bx-13,top+2,0.8)
    seg(bx+9,top,bx+13,top+2,0.8)
    -- Little tape stripe in middle of front face
    span(top+4,bx-5,bx+5)
  end

  -- Desk floor (leaves a tiny cliff gap on the far right during the mug gag!)
  local deskEnd=action=="mug" and 88 or cols
  if not opts.no_floor then
    span(ground,1,deskEnd)
    if action=="mug" then seg(deskEnd,ground,deskEnd,rows,0) end
  end

  -- Mug prop + dramatic *CRASH!* burst off the desk edge
  if action=="mug" then
    local mx=opts.no_sky and (mugX-15) or mugX
    local my=ground-8+mugY
    if my<rows then
      rect(mx-4,my,mx+4,my+7)
      rect(mx-2.5,my+1.5,mx+2.5,my+5.5,"0")
      -- Mug handle
      span(my+1.5,mx+4,mx+7); span(my+5.5,mx+4,mx+7)
      seg(mx+7,my+1.5,mx+7,my+5.5,0)
      -- Tiny steam wisp before it falls
      if not mugFall then
        local sw=sin(frame*0.35)*1.2
        seg(mx-1+sw,my-2,mx+sw,my-5,0)
        seg(mx+2-sw,my-2,mx+1-sw,my-4,0)
      end
    end
    if mugFall and mugY>8 and frame%6<4 then
      -- Comic crash rays rising from off-screen floor!
      local cx0=opts.no_sky and 77 or 91
      seg(cx0,rows-2,cx0-4,rows-9,0)
      seg(cx0+3,rows-2,cx0+3,rows-11,0)
      seg(cx0+6,rows-2,cx0+8,rows-8,0)
      stamp(cx0-3,ground-14,BANG)
    end
  end

  -- Sneaky cucumber sitting behind Mochi!
  if action=="cucumber" then
    oval(36,ground-2.5,6.5,2.4)
    for dx=-4,4,3 do span(ground-2.5,36+dx,36+dx,"0") end
  end

  -- Zipping laser dot!
  if action=="laser" then
    oval(laserX,laserY,2.2,2.2)
    oval(laserX,laserY,1.0,1.0,"0")
    span(laserY,laserX,laserX)
  end

  -- Cardboard box (drawn behind/around Mochi when squeezed inside!)
  if action=="box" and not inBox then drawBox(boxX) end

  local dir=yaw>=0 and 1 or -1
  local bx=x
  local footY=ground-1-lift

  if inBox then
    -- "If I fits, I sits": chubby liquid cat overflowing a tiny cardboard box!
    drawTail(boxX-9,ground-10,-1,0)
    oval(boxX,ground-11,10.5,6.5)
    drawHead(boxX,ground-17,0,"happy")
    drawBox(boxX)
    -- Two cute little white paws hooked right over the front box rim!
    oval(boxX-4,ground-10,2.0,1.4,"0"); span(ground-10,boxX-5,boxX-3)
    oval(boxX+4,ground-10,2.0,1.4,"0"); span(ground-10,boxX+3,boxX+5)
  elseif action=="loaf" then
    -- Immaculate deadpan rectangular cat loaf!
    local ly=ground-6
    rect(bx-11,ly-3,bx+11,ground-1)
    oval(bx-9,ly,4,4.5); oval(bx+9,ly,4,4.5)
    oval(bx,ly+1,4.5,3.2,"0")
    drawHead(bx,ly-7,0,"normal")
    stamp(bx+10,ly-13-(frame%16)*0.4,ZZZ)
  elseif action=="stretch" then
    -- Iconic downward-dog big cat stretch!
    local s=sin(clamp(age/12,0,1)*pi/2)
    drawTail(bx-11,ground-11-s*5,-1,0)
    -- High arched rump + low stretched chest
    oval(bx-7,ground-8-s*4,5.5,5)
    oval(bx+4,ground-4,6,3.8)
    seg(bx-7,ground-8-s*4,bx+4,ground-4,3.4)
    -- Back legs tall, front paws stretched way out flat on the desk!
    seg(bx-9,ground-8-s*3,bx-10,ground-1,1.1)
    seg(bx+7,ground-3,bx+16+s*4,ground-1.5,1.0)
    oval(bx+17+s*4,ground-1.5,1.8,1.1,"0")
    drawHead(bx+9,ground-7,1,"happy")
  else
    -- Dynamic articulated cat body (prowl, mug-push, cucumber launch, laser, zoomies, tail, knead)
    local tdir=abs(yaw)>0.2 and -dir or -1
    local bodyY=footY-8.5-arch*3
    local bodyRx=abs(yaw)>0.35 and 9.5 or 7.2
    local bodyRy=5.5+arch*2.5

    -- Animated cat tail (puffs huge on cucumber!)
    drawTail(bx+tdir*(bodyRx-2),bodyY-1,tdir,tailPuff)

    -- Body drawn first so arched belly cutout never clips the legs!
    if arch>0.2 then
      oval(bx,bodyY-arch*2,bodyRx,bodyRy)
      oval(bx,bodyY+3.5,bodyRx*0.42,arch*2.4,"0")
    else
      oval(bx,bodyY,bodyRx,bodyRy)
    end
    -- White tuxedo chest bib
    oval(bx+yaw*3,bodyY+1.5,bodyRx*0.42,bodyRy*0.48,"0")

    -- Legs with cute white tuxedo mittens!
    local midAir=lift>6
    for i=-1,1,2 do
      local lx=bx+i*(abs(yaw)>0.35 and 5.5 or 3.2)
      local step=abs(vx)>0.2 and sin(stride+i*pi)*3.2 or 0
      local kneadOff=(action=="knead") and (sin(frame*0.65+i*pi)*2.5) or 0
      local fx=lx+step+(midAir and i*3.5 or 0)
      local fy=footY-math.max(0,step*0.6)-math.max(0,kneadOff)+(midAir and 2 or 0)
      seg(lx,bodyY+bodyRy-2.5,fx,fy,1.1)
      -- Crisp white mitten paw!
      oval(fx,fy-0.5,1.6,1.1)
      span(fy-0.5,fx-0.8,fx+0.8,"0")
    end

    -- Extended pushing paw during mug gag (without breaking eye contact!)
    if action=="mug" and age>=16 and age<36 then
      local push=clamp((age-16)*0.9,0,13)
      seg(bx+5,bodyY+1,bx+7+push,ground-4.5,1.0)
      oval(bx+8+push,ground-4.5,1.8,1.3)
      span(ground-4.5,bx+7.5+push,bx+8.5+push,"0")
    end

    -- Head + mood
    local hx=bx+yaw*(abs(yaw)>0.35 and 7.5 or 0)
    local hy=bodyY-bodyRy-3.2+(action=="laser" and 2.5 or 0)
    local mood="normal"
    if action=="mug" and age>=12 then mood="deadpan"
    elseif action=="cucumber" and age>=13 then mood="wide"
    elseif action=="knead" then mood="happy"
    elseif action=="laser" or action=="zoomies" then mood="wide" end
    drawHead(hx,hy,yaw,mood)

    -- Comic effects
    if action=="cucumber" and age>=13 and age<=24 then
      stamp(hx-1,math.max(opts.no_sky and 13 or 1,hy-16),BANG)
    elseif action=="knead" and frame%10<6 then
      stamp(bx-2+sin(frame*0.3)*4,hy-15-(frame%10)*0.4,HEART)
    elseif action=="zoomies" and abs(vx)>1.2 then
      local dd=vx>0 and -1 or 1
      oval(bx+dd*11,ground-2,2.2,1.6)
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
    {text="MOCHI",x=8,y=2},
    {text=caption,x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Mochi",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return pinText or caption end,
  render=function(e) update(e); return view() end,
}
