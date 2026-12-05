-- Name: Kazoo
-- A dramatic punk cockatoo: opera, headbanging, shiny heists and loud opinions.
local moves={
  {"strut",26,"Swagger check"},
  {"daynight",62,"Nighttime..."},
  {"opera",44,"High C!!"},
  {"sneak",36,"Nothing to see here"},
  {"heist",52,"Ooh! Shiny!!"},
  {"headbang",42,"Punk rock solo!"},
  {"bonk",40,"Meant to do that."},
  {"glare",34,"Still working?"},
  {"shriek",36,"Testing acoustics!"},
  {"boogie",42,"Disco feathers"},
  {"fluff",36,"Maximum poof!"},
  {"snooze",36,"Power nap... zzz"},
}
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function clamp(n,a,b) return math.max(a,math.min(b,n)) end
local function isNightPhase(a)
  return a<=15 or (a>=28 and a<=38) or (a>=48 and a<=54)
end

local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText=false,nil,nil
local moodMap={cheer={"boogie",42,"Disco feathers"},rain={"fluff",36,"Puffed for rain!"},
  hurry={"heist",52,"Gotta dash!"},alert={"daynight",62,"Nighttime..."},
  sleep={"snooze",40,"Power nap... zzz"}}
local x,target,vx,yaw=48,66,0,1
local squash,lift,stride,headBob=1,0,0,0
local crest,beak,puff=0.6,0,0
local shinyX,hasShiny=22,false
local NOTE={"00110","00101","00100","11100","11100"}
local STAR={"010","111","010"}
local BANG={"11","11","11","00","11"}
local ZZZ={"1111","0010","0100","1111"}

local function choose(name,frames,label,dest)
  action,duration,caption,age=name,frames,label,0
  target=dest or x
  if name=="heist" then
    shinyX=x<50 and 76 or 24
    target=shinyX
    hasShiny=false
  elseif name~="strut" then
    hasShiny=false
  end
end

local function set_mood(m,text)
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("snooze",140,text or "Calm perch",50)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=moodMap[m]
    choose(mm[1],mm[2],text or mm[3],mm[1]=="boogie" and 50 or x)
  end
end

local function update(e)
  if e~="tick" then return end
  frame,age=frame+1,age+1
  if age>=duration then
    if pinned and moodMap[pinned] then
      local mm=moodMap[pinned]
      choose(mm[1],mm[2],pinText or mm[3],mm[1]=="boogie" and 50 or x)
    elseif calm and action~="snooze" then
      choose("snooze",140,"Calm perch",50)
    else
      visit=visit%#moves+1
      local m=moves[visit]
      local roam=m[1]=="strut" or m[1]=="sneak"
      local dest=roam and (x<50 and 72 or 28) or x
      if m[1]=="glare" or m[1]=="boogie" or m[1]=="daynight" then dest=50 end
      choose(m[1],m[2],m[3],dest)
    end
  end
  if action=="daynight" then
    caption=pinText or (isNightPhase(age) and "Nighttime..." or "DAYTIME!!")
  end
  if action=="heist" then
    if not hasShiny and abs(x-shinyX)<5 then
      hasShiny=true
      caption="Mine now!!"
      target=shinyX<48 and 64 or 26
    end
  end
  local delta=target-x
  local spd=action=="sneak" and 0.65 or (action=="heist" and hasShiny) and 1.85 or 1.25
  local wantVx=clamp(delta*0.2,-spd,spd)
  if action=="bonk" and age<12 then wantVx=(yaw>=0 and 1 or -1)*1.4 end
  vx=vx+(wantVx-vx)*0.28
  x=clamp(x+vx,18,64)
  stride=stride+abs(vx)*0.55

  local face=abs(delta)>1.5 and (delta>0 and 1 or -1) or yaw
  if action=="glare" or action=="boogie" or action=="fluff" or action=="daynight" then face=0
  elseif action=="opera" or action=="shriek" then face=x<50 and 1 or -1 end
  yaw=yaw+(face-yaw)*0.25

  local dnNight=action=="daynight" and isNightPhase(age)
  local dnDay=action=="daynight" and not dnNight
  local wantSquash=action=="sneak" and 0.66
    or action=="bonk" and (age>=10 and 0.45 or 1.15)
    or action=="glare" and 1.16
    or dnNight and 0.86
    or dnDay and 1.14
    or action=="snooze" and 0.82
    or 1
  squash=squash+(wantSquash-squash)*0.24

  local dayPop=dnDay and ((age>=16 and age<=20) or (age>=39 and age<=43) or (age>=55 and age<=59))
  local wantLift=action=="boogie" and 4.5*abs(sin(frame*0.36))
    or action=="bonk" and (age<10 and 9*sin(age*pi/10) or 0)
    or action=="shriek" and 2*abs(sin(frame*0.75))
    or dayPop and 3.8
    or (action=="heist" and hasShiny) and 2.5*abs(sin(frame*0.5))
    or 0
  lift=lift+(wantLift-lift)*0.38

  local wantCrest=action=="shriek" and 1.35
    or dnDay and 1.4
    or dnNight and 0
    or action=="headbang" and 1.2
    or action=="opera" and 1.05
    or action=="fluff" and 1.25
    or (action=="sneak" or action=="snooze") and 0.08
    or 0.6
  crest=crest+(wantCrest-crest)*0.26

  local wantBeak=action=="shriek" and (0.85+0.15*sin(frame*0.9))
    or dnDay and 1.0
    or action=="opera" and (0.55+0.4*abs(sin(frame*0.32)))
    or (action=="heist" and hasShiny) and 0.32
    or (action=="glare" and age>18 and age<24) and 0.4
    or 0
  beak=beak+(wantBeak-beak)*0.35

  local wantPuff=action=="fluff" and (age>5 and age<27 and 1 or 0) or 0
  puff=puff+(wantPuff-puff)*0.28

  local wantBob=action=="headbang" and sin(frame*0.75)*5.5
    or action=="opera" and -2.5
    or action=="bonk" and (age>=10 and 5 or -1)
    or action=="snooze" and 2.2
    or 0
  headBob=headBob+(wantBob-headBob)*0.35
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

  if not opts.no_floor then span(ground,1,cols) end

  -- Unclaimed shiny trinket on the floor during heist
  if action=="heist" and not hasShiny then
    oval(shinyX,ground-3,2.5,2.5)
    oval(shinyX,ground-3,1.1,1.1,"0")
    if frame%6<3 then stamp(shinyX-1,ground-9,STAR) end
  end

  local dir=yaw>=0 and 1 or -1
  local jitter=action=="shriek" and sin(frame*2.3)*1.2
    or (action=="fluff" and puff>0.4) and sin(frame*2.1)*1.8
    or 0
  local bx=x+jitter
  local bonked=action=="bonk" and age>=10
  local footY=ground-1-lift
  local bodyY=footY-10*squash+(bonked and 1 or 0)
  local bodyRx=8+3.6*puff+(bonked and 2 or 0)
  local bodyRy=7.5*squash+3.2*puff

  -- Legs and feet (tuck one foot when snoozing, kick behind when bonked)
  if bonked then
    for d=-1,1,2 do
      local kick=sin(frame*0.85+d*2)*3
      seg(bx-dir*6,bodyY,bx-dir*13,bodyY-5+kick,0.6)
      span(bodyY-5+kick,bx-dir*15,bx-dir*12)
    end
  else
    for d=-1,1,2 do
      local tucked=action=="snooze" and d==1
      local tap=(action=="glare" and d==1) and (frame%8<4 and -2 or 0) or 0
      local step=abs(vx)>0.15 and sin(stride)*d*3 or 0
      local boogie=action=="boogie" and sin(frame*0.36+d*pi)*2 or 0
      local fx=bx+d*3.2+step
      local fy=tucked and (footY-4) or (footY+tap-math.max(0,step*0.6)-math.max(0,boogie))
      seg(bx+d*2.5,bodyY+bodyRy-2,fx,fy,0.5)
      span(fy,fx-2,fx+2.2)
    end
  end

  -- Forked tail feathers opposite facing direction
  local dnNight=action=="daynight" and isNightPhase(age)
  local dnDay=action=="daynight" and not dnNight
  if dnNight then
    if not opts.no_sky then
      oval(82,10,4.5,4.5); oval(84.2,9,4,4,"0")
      local stars={{16,9},{28,16},{68,14},{91,19}}
      for i,s in ipairs(stars) do
        if (frame+i*3)%8<6 then stamp(s[1],s[2],STAR) else span(s[2]+1,s[1]+1,s[1]+1) end
      end
    end
    -- Wings clamped tightly up and over head like a hooded cloak!
    oval(bx,bodyY-5,11.5,12.5)
    tri(bx-11,bodyY-4,bx-13.5,bodyY+7,bx,bodyY+7)
    tri(bx+11,bodyY-4,bx+13.5,bodyY+7,bx,bodyY+7)
    -- Crisp curved white wing-fold seams & center cloak parting
    for d=-1,1,2 do
      seg(bx+d*2,bodyY-16,bx+d*7.5,bodyY-9,0,"0")
      seg(bx+d*7.5,bodyY-9,bx+d*9.5,bodyY+4,0,"0")
    end
    seg(bx,bodyY-12,bx,bodyY+5,0,"0")
  else
  local tdir=abs(yaw)>0.2 and -dir or -1
  local wag=sin(frame*0.28+(action=="boogie" and frame*0.3 or 0))*2
  if not dnDay then
    tri(bx+tdir*5,bodyY+2,bx+tdir*16,bodyY+5+wag,bx+tdir*13,bodyY-1+wag)
    tri(bx+tdir*6,bodyY+3,bx+tdir*14,bodyY+8+wag,bx+tdir*11,bodyY+2+wag)
  end

  -- Plump torso + crisp white belly patch
  oval(bx,bodyY,bodyRx,bodyRy)
  oval(bx+yaw*2.2,bodyY+1.5,bodyRx*0.5,bodyRy*0.55,"0")

  -- Flapping / posed wings
  local wingFlap=action=="boogie" and sin(frame*0.42)*7
    or action=="shriek" and (5+3*sin(frame*0.8))
    or action=="headbang" and sin(frame*0.75)*5
    or (action=="bonk" and not bonked) and 8*sin(age*0.9)
    or 0
  if dnDay then
    -- DAYTIME!! Massive dramatic wings flung wide open!
    local flare=sin(frame*0.9)*1.5
    for d=-1,1,2 do
      tri(bx+d*5,bodyY-4,bx+d*24,bodyY-10+flare,bx+d*20,bodyY+3+flare)
      tri(bx+d*5,bodyY+4,bx+d*21,bodyY+3+flare,bx+d*8,bodyY-3)
      -- Fanned primary feather tips & crisp white wing bar
      for f=0,2 do
        seg(bx+d*20,bodyY-7+f*4+flare,bx+d*(25-f),bodyY-9+f*5+flare,0.5)
      end
      seg(bx+d*8,bodyY-2,bx+d*18,bodyY-4+flare,0,"0")
    end
  elseif abs(yaw)<0.45 then
    for d=-1,1,2 do
      local wy=bodyY-1-wingFlap*(action=="boogie" and d or 1)
      tri(bx+d*6,bodyY-2,bx+d*(13+puff*2),wy+2,bx+d*8,bodyY+5)
      seg(bx+d*7,bodyY,bx+d*11,wy+2,0,"0")
    end
  else
    -- Side wing with crisp white contour arc so it pops from the body
    local wx=bx-dir*2
    local wy=bodyY-wingFlap*0.6
    oval(wx,wy+1,5.5,4.2)
    seg(wx-dir*3,wy-1,wx+dir*3,wy+3,0,"0")
    if wingFlap>1.5 then
      tri(wx,wy-1,wx-dir*10,wy-7-wingFlap*0.4,wx-dir*4,wy+2)
    end
  end

  -- Head position (articulated for opera tilt, headbang whip, bonk slump)
  local hx=bx+yaw*(4.5+headBob*0.55)+(bonked and dir*5.5 or 0)
  local hy=bodyY-bodyRy-3.5+abs(headBob)*0.45+(bonked and 3.5 or 0)
  if action=="opera" then hx=hx-dir*1.5; hy=hy-1.2 end
  if action=="sneak" then hx=hx+dir*2.5; hy=hy+2.5 end
  local headRx=6.3+1.5*puff
  local headRy=5.5+1.3*puff

  -- Iconic punk mohawk crest: 5 articulated feathers!
  local fan=crest
  for i=-2,2 do
    local baseA=-pi/2-yaw*0.35+headBob*0.09
    local spread=i*(0.16+0.26*fan)
    local a=baseA+spread+(1-fan)*(-dir*0.7)
    local len=4+fan*8.5-(abs(i)==2 and 2.5 or abs(i)==1 and 1 or 0)
    local rx=hx+cos(a)*headRx*0.65
    local ry=hy+sin(a)*headRy*0.65
    local tx=hx+cos(a)*(headRx*0.6+len)+sin(frame*0.35+i)*fan*0.7
    local ty=hy+sin(a)*(headRy*0.6+len)
    tri(rx-1.1,ry,rx+1.1,ry,tx,ty)
  end

  -- Head circle
  oval(hx,hy,headRx,headRy)

  -- Articulated hinged beak (side profile or cute front diamond)
  local mx,my=hx+yaw*(headRx-0.5),hy+1
  if abs(yaw)>0.35 then
    local open=beak*5.5
    -- Upper hooked beak
    tri(mx,my-2.5,mx+dir*7.5,my-0.5-open*0.65,mx,my+0.4-open*0.3)
    -- Lower jaw swings down when screaming/singing
    tri(mx,my+0.3,mx+dir*5.8,my+1.5+open,mx,my+2.6+open*0.4)
    if beak>0.25 then
      -- White mouth interior makes the scream pop!
      tri(mx+dir*0.5,my-0.2,mx+dir*5,my+0.2,mx+dir*4,my+1+open*0.7,"0")
    end
  else
    -- Front-facing beak (opens wide for DAYTIME!!)
    local open=beak*3.0
    if beak>=0.5 then
      tri(hx-2.0,my+0.4,hx+2.0,my+0.4,hx,my+2.6+open,"0")
    else
      tri(hx-2.2,my-1,hx+2.2,my-1,hx,my+2.5+open,"0")
      tri(hx-1.2,my-0.5,hx+1.2,my-0.5,hx,my+1.6)
    end
  end

  -- Shiny treasure held proudly in beak!
  if hasShiny then
    local sx,sy=mx+dir*6.5,my+1.5
    oval(sx,sy,2.4,2.4)
    oval(sx,sy,1.0,1.0,"0")
  end

  -- Expressive eyes
  local blinking=action=="snooze" or frame%47<2
  local happy=action=="boogie" or (action=="opera" and age%14<8)
  local angry=action=="glare"
  local wide=action=="shriek" or dnDay or (action=="heist" and not hasShiny and age<12)
  for d=-1,1,2 do
    if d*yaw>-0.6 then
      local ex=hx+d*2.7+yaw*1.8
      local ey=hy-1
      if blinking then
        span(ey,ex-1.5,ex+1.5,"0")
      elseif bonked then
        -- Stunned X eyes
        span(ey-1,ex-1,ex-1,"0"); span(ey-1,ex+1,ex+1,"0")
        span(ey,ex,ex,"0")
        span(ey+1,ex-1,ex-1,"0"); span(ey+1,ex+1,ex+1,"0")
      elseif happy then
        span(ey,ex-1.5,ex+1.5,"0"); span(ey-1,ex-0.5,ex+0.5,"0")
      else
        local er=dnDay and 2.0 or wide and 2.4 or 1.8
        oval(ex,ey,er,er,"0")
        local lookX=action=="sneak" and (sin(frame*0.25)>0 and 0.9 or -0.9) or yaw*0.8
        span(ey,ex+lookX,ex+lookX)
        if angry then
          span(ey-2,ex-2,ex+2)
          span(ey-1,ex-d*0.5,ex-d*1.8)
        end
      end
    end
  end

  -- Visual sound effects & comic props!
  if dnDay then
    if not opts.no_sky then
      oval(82,10,4.2,4.2)
      for i=0,7 do
        local a=i*pi/4+frame*0.08
        local r1=6.2
        local r2=8.5+(i%2)*1.5
        seg(82+cos(a)*r1,10+sin(a)*r1,82+cos(a)*r2,10+sin(a)*r2,0)
      end
      if frame%4<3 then stamp(17,11,BANG) end
    end
  elseif action=="opera" or action=="headbang" then
    local count=action=="opera" and 3 or 2
    for i=1,count do
      local p=(age*1.4+i*14)%34
      local nx=mx+dir*(7+p*0.7)
      local ny=math.max(opts.no_sky and 17 or 1,my-5-p*0.55+sin(p*0.4+i)*3)
      if action=="headbang" then
        nx=hx+(i==1 and -15 or 13)+sin(frame*0.3+i)*3
        ny=math.max(opts.no_sky and 13 or 1,hy-10-(p%16))
      end
      stamp(nx,ny,NOTE)
    end
  elseif action=="shriek" then
    -- Expanding bold shockwave arcs + exclamation mark clear of crest
    for r=1,3 do
      local rad=6+((age*2+r*7)%18)
      for k=-3,3 do
        local a=k*0.18
        local sx=mx+dir*(2+cos(a)*rad)
        local sy=math.max(opts.no_sky and 17 or 1,my+sin(a)*rad)
        span(sy,sx,sx+1)
      end
    end
    if frame%4<2 then stamp(hx-dir*15,hy-11,BANG) end
  elseif bonked then
    -- Orbiting dizzy stars above bonked bird
    for i=1,3 do
      local a=frame*0.28+i*2*pi/3
      stamp(hx+cos(a)*8-1,hy-10+sin(a)*2.5-1,STAR)
    end
  elseif action=="fluff" and puff>0.3 then
    -- Floating shed feathers
    for i=1,4 do
      local p=(age+i*7)%22
      local fx=bx+(i-2.5)*11+sin(p*0.4+i)*3
      local fy=bodyY-8-p*0.5
      span(fy,fx-1,fx+1)
    end
  elseif action=="heist" and not hasShiny and age<10 then
    stamp(hx,hy-15,BANG)
  elseif action=="snooze" then
    local zoff=(frame%18)*0.4
    stamp(hx+6,hy-10-zoff,ZZZ)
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
    {text="KAZOO",x=8,y=2},
    {text=caption,x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Kazoo",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return caption end,
  render=function(e) update(e); return view() end,
}
