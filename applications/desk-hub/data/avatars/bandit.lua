-- Name: Bandit
-- A chaotic desk raccoon: dumpster dives, lid helmets and cotton-candy tragedy.
local moves={
  {"slink",34,"Nothing suspicious..."},
  {"dive",44,"*CLATTER* *CLANG*"},
  {"helmet",42,"Behold! Sir Trash!"},
  {"cotton",56,"Ooh! Fluffy snack!"},
  {"caught",34,"I was just tidying!"},
  {"heist",48,"Borrowing this!!"},
  {"chitter",40,"*CHITTER* *GRUMBLE*"},
  {"wash",36,"Squeaky clean paws"},
  {"peek",32,"Got any snacks?"},
  {"snooze",36,"Trash coma... zzz"},
}
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function clamp(n,a,b) return math.max(a,math.min(b,n)) end

local canX=25
local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText,moodAlt=false,nil,nil,0
local moodMap={
  cheer={{"helmet",42,"Behold! Sir Trash!"},{"peek",32,"Got any snacks?"}},
  rain={{"wash",36,"Puddle wash!"},{"slink",34,"Wet fur..."}},
  hurry={{"slink",30,"Gotta bolt!"},{"peek",28,"Hurry up!"}},
  alert={{"chitter",40,"*CHITTER* *GRUMBLE*"},{"caught",34,"Whoa!! Move!!"}},
  sleep={{"snooze",40,"Trash coma... zzz"}},
}
local embedSkip={dive=true,cotton=true,heist=true}
local ambKeep={slink=true,peek=true,wash=true,helmet=true}
local x,target,vx,yaw=52,72,0,1
local squash,lift,stride,canShake=1,0,0,0
local inCan,hasLid,hasLoot=false,false,false
local lootX=68
local BANG={"11","11","11","00","11"}
local QMARK={"1110","0011","0110","0000","0100"}
local ZZZ={"1111","0010","0100","1111"}
local SPARK={"010","111","010"}

local function choose(name,frames,label,dest)
  action,duration,caption,age=name,frames,label,0
  target=dest or x
  inCan=false
  if name=="dive" then
    target=canX; hasLid=false; hasLoot=false
  elseif name=="helmet" then
    hasLid=true; hasLoot=false; x=canX+16; target=66
  elseif name=="cotton" then
    hasLid=false; hasLoot=false; target=56
  elseif name=="heist" then
    hasLid=false; hasLoot=false; lootX=68; target=lootX
  elseif name=="chitter" then
    hasLid=false; hasLoot=false; target=canX
  else
    hasLid=false; hasLoot=false
  end
end

local function pickMood(m)
  local list=moodMap[m]
  moodAlt=moodAlt+1
  return list[(moodAlt-1)%#list+1]
end

local function set_mood(m,text)
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("snooze",140,text or "Calm nap...",48)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then calm=false; pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=pickMood(m)
    local dest=mm[1]=="wash" and 58 or mm[1]=="snooze" and 48 or x
    choose(mm[1],mm[2],text or mm[3],dest)
  else
    for _,mv in ipairs(moves) do if mv[1]==m then calm=false; pinned=nil; pinText=text; choose(m,80,text or mv[3],x); return end end
  end
end

local function update(e,ctx)
  if e~="tick" then return end
  ctx=ctx or {}
  frame,age=frame+1,age+1
  if ctx.no_props and (action=="dive" or action=="chitter" or action=="helmet") then
    inCan=false; hasLid=false; action="peek"
  end
  if age>=duration then
    if pinned and moodMap[pinned] then
      local mm=pickMood(pinned)
      local act=mm[1]
      if ctx.no_props and (act=="chitter" or act=="helmet") then act=pinned=="alert" and "caught" or "peek" end
      local dest=ctx.focus_x and clamp(ctx.focus_x,24,68) or (act=="wash" and 58 or act=="snooze" and 48 or x)
      choose(act,mm[2],pinText or mm[3],dest)
    elseif calm and action~="snooze" then
      choose("snooze",140,"Calm nap...",ctx.focus_x and clamp(ctx.focus_x,24,68) or 48)
    else
      local m
      for _=1,#moves do
        visit=visit%#moves+1
        m=moves[visit]
        if (not ctx.ambient or ambKeep[m[1]]) and (not ctx.embedded or not embedSkip[m[1]])
          and (not ctx.no_props or (m[1]~="dive" and m[1]~="chitter" and m[1]~="helmet")) then break end
      end
      local dest=ctx.focus_x and clamp(ctx.focus_x,24,68) or x
      if not ctx.focus_x then
        if m[1]=="slink" then dest=x<52 and 68 or 42
        elseif m[1]=="peek" then dest=54
        elseif m[1]=="wash" then dest=58
        elseif m[1]=="snooze" then dest=48 end
      end
      choose(m[1],m[2],m[3],dest)
    end
  end
  if ctx.focus_x and not inCan and action~="dive" and action~="chitter" then
    target=clamp(ctx.focus_x,ctx.no_props and 22 or 38,68)
  end

  -- Multi-beat story beats
  if action=="dive" then
    if not inCan and abs(x-canX)<6 then
      inCan=true; x=canX; vx=0
    end
  elseif action=="cotton" then
    if age==17 then caption="Gotta wash it..."
    elseif age==31 then caption="WAIT. WHERE IS IT?!" end
  elseif action=="heist" then
    if not hasLoot and abs(x-lootX)<6 then
      hasLoot=true; caption="Mine now! *tiptoe*"; target=42
    end
  end

  if inCan then
    x=canX; vx=0
  else
    local delta=target-x
    local spd=action=="slink" and 0.9
      or action=="dive" and 2.1
      or action=="chitter" and 2.0
      or (action=="heist" and hasLoot) and 1.35
      or 1.25
    local minX=(action=="dive" or action=="chitter") and canX or (ctx.no_props and 22 or 38)
    local wantVx=clamp(delta*0.22,-spd,spd)
    vx=vx+(wantVx-vx)*0.28
    x=clamp(x+vx,minX,68)
    stride=stride+abs(vx)*0.6
  end

  local face=abs(target-x)>1.5 and (target>x and 1 or -1) or yaw
  if ctx.focus_x and abs(ctx.focus_x-x)>6 and action~="snooze" then face=ctx.focus_x>x and 1 or -1
  elseif action=="caught" or action=="peek" or action=="snooze" then face=0
  elseif action=="cotton" or action=="wash" then face=1
  elseif action=="chitter" then face=1 end
  yaw=yaw+(face-yaw)*0.26

  local wantSquash=action=="slink" and 0.72
    or action=="caught" and 1.18
    or action=="snooze" and 0.68
    or 1
  squash=squash+(wantSquash-squash)*0.25

  local wantLift=0
  if action=="dive" and not inCan and abs(x-canX)<16 then
    wantLift=11*sin(clamp((16-abs(x-canX))/16,0,1)*pi)
  elseif action=="chitter" then
    if abs(x-canX)<5 then wantLift=11.5+1.5*abs(sin(frame*0.65))
    else wantLift=9*sin(clamp((22-abs(x-canX))/22,0,1)*pi) end
  elseif action=="helmet" then
    wantLift=2*abs(sin(stride))
  elseif action=="heist" and hasLoot then
    wantLift=2.4*abs(sin(stride*1.2))
  end
  lift=lift+(wantLift-lift)*0.36

  if inCan then canShake=sin(frame*2.1)*1.6
  else canShake=canShake*0.75 end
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

  local function drawLid(lx,ly,w)
    rect(lx-w,ly,lx+w,ly+2)
    -- Little curved handle on top of the lid
    span(ly-2,lx-2.5,lx+2.5)
    span(ly-1,lx-2.5,lx-2); span(ly-1,lx+2,lx+2.5)
  end

  local function drawCan(cx,showLid)
    local topY=ground-15
    for dy=0,14 do
      local u=dy/14
      local half=9.5-u*2.2
      span(topY+dy,cx-half,cx+half)
    end
    -- Vertical corrugated white ribs so it reads unmistakably as a metal trash can
    for d=-1,1 do
      local rx=cx+d*4
      seg(rx,topY+2,rx-d*0.8,ground-2,0,"0")
    end
    -- Top lip
    rect(cx-10.5,topY-1,cx+10.5,topY+1)
    span(topY+1,cx-9,cx+9,"0")
    if showLid then drawLid(cx,topY-3,10) end
  end

  local function drawRingTail(ox,oy,dx,dy,segs)
    -- Iconic black-and-white ringed raccoon tail!
    for i=1,segs do
      local u=i/segs
      local tx=ox+dx*u+sin(frame*0.28-u*3.5)*2.4*u
      local ty=oy+dy*u-sin(u*pi)*3
      local r=2.0+sin(u*pi)*1.7
      oval(tx,ty,r,r)
    end
    -- Crisp alternating white rings carved across the dark fluffy tail
    for i=3,segs-2,4 do
      local u=i/segs
      local tx=ox+dx*u+sin(frame*0.28-u*3.5)*2.4*u
      local ty=oy+dy*u-sin(u*pi)*3
      local r=1.1+sin(u*pi)*0.95
      oval(tx,ty,r*0.7,r*0.85,"0")
    end
  end

  if not opts.no_floor then span(ground,1,cols) end

  local cx=canX+canShake
  -- Puddle for cotton candy tragedy & paw washing
  if not opts.no_props and (action=="cotton" or action=="wash") then
    oval(68,ground,10,2)
    oval(68,ground,7,0.8,"0")
    if action=="cotton" and age>=18 and age<=30 then
      -- Dissolving fizz bubbles!
      for i=1,3 do
        local p=(age+i*4)%10
        span(ground-2-p*0.7,65+i*2.5,65+i*2.5)
      end
    end
  end

  -- Unclaimed shiny donut/loot during heist
  if action=="heist" and not hasLoot then
    oval(lootX,ground-4,4,3.5)
    oval(lootX,ground-4,1.6,1.4,"0")
    if frame%6<3 then stamp(lootX-1,ground-11,SPARK) end
  end

  if inCan then
    local wag=sin(frame*0.55)*5
    drawRingTail(cx,ground-16,wag,-16,13)
    drawCan(cx,false)
    drawLid(cx+17,ground-2,7.5)
    if frame%6<3 then
      stamp(cx-14,ground-23,SPARK)
      stamp(cx+11,ground-25,BANG)
    end
  else
    if not opts.no_props then drawCan(cx,not hasLid) end

    local dir=yaw>=0 and 1 or -1
    local bx=x
    local footY=ground-1-lift
    local bodyRx=action=="snooze" and 9.5 or 7.5
    local bodyRy=action=="snooze" and 5.5 or (6.8*squash)
    local bodyY=footY-4-bodyRy+(action=="snooze" and 3 or 0)

    -- Ringed tail trailing behind (or curled across body like a blanket when snoozing!)
    if action~="snooze" then
      local tdir=abs(yaw)>0.2 and -dir or -1
      drawRingTail(bx+tdir*5,bodyY+2,tdir*15,-5,12)
    end

    -- Hind legs & paws
    if action~="snooze" then
      for d=-1,1,2 do
        local step=abs(vx)>0.15 and sin(stride)*d*3.2 or 0
        local fx=bx+d*3.2+step
        local fy=footY-math.max(0,step*0.6)
        seg(bx+d*2.8,bodyY+bodyRy-2,fx,fy,1.0)
        span(fy,fx-1.8,fx+1.8)
      end
    end

    -- Plump chubby raccoon torso + lighter belly
    oval(bx,bodyY,bodyRx,bodyRy)
    oval(bx+yaw*2,bodyY+1.5,bodyRx*0.48,bodyRy*0.52,"0")

    -- Head (white face + iconic BLACK BANDIT MASK + pointed ears!)
    local hx=bx+yaw*(action=="slink" and 5.5 or 2.8)+(action=="snooze" and 3 or 0)
    local hy=bodyY-bodyRy-3.2+(action=="slink" and 3.5 or 0)+(action=="snooze" and 4.5 or 0)
    if action=="cotton" and age>=31 then hy=hy+1.5 end
    local headRx,headRy=7.2,5.8

    -- Pointed raccoon ears (black outer + white inner notch)
    for d=-1,1,2 do
      local ex=hx+d*4.5
      tri(ex-2.2,hy-3.5,ex+d*1.8,hy-10,ex+2.2,hy-3.5)
      tri(ex-0.8,hy-4.5,ex+d*1.0,hy-7.8,ex+0.8,hy-4.5,"0")
    end

    -- Crisp white raccoon face framed by black outline
    oval(hx,hy,headRx,headRy)
    oval(hx,hy+0.3,headRx-1.4,headRy-1.3,"0")

    -- BOLD BLACK BANDIT EYE-MASK across the white face!
    local maskX=hx+yaw*1.5
    oval(maskX-2.8,hy-0.8,3.0,2.2)
    oval(maskX+2.8,hy-0.8,3.0,2.2)
    span(hy-1,maskX-3,maskX+3)

    -- Expressive white eyes inside the black bandit mask!
    local blink=action=="snooze" or frame%46<2
    local shocked=action=="caught" or (action=="cotton" and age>=31)
    local happy=action=="helmet" or action=="wash"
    for d=-1,1,2 do
      local ex=maskX+d*2.7
      local ey=hy-0.8
      if blink then
        span(ey,ex-1.2,ex+1.2,"0")
      elseif happy then
        span(ey,ex-1.3,ex+1.3,"0"); span(ey-1,ex-0.5,ex+0.5,"0")
      else
        local er=shocked and 1.7 or 1.3
        oval(ex,ey,er,er,"0")
        local lookX=action=="slink" and (sin(frame*0.3)*0.8) or yaw*0.6
        span(ey,ex+lookX,ex+lookX)
      end
    end

    -- Cute black raccoon snout/nose + shocked/chittering mouth
    local nx=hx+yaw*2.4
    oval(nx,hy+2.0,1.4,1.0)
    if (action=="cotton" and age>=31) or (action=="chitter" and frame%4<2) then
      oval(nx,hy+3.8,1.5,1.2)
    elseif action=="caught" then
      span(hy+3.6,nx-1.2,nx+1.2)
    end

    -- Metal trash-can lid worn proudly as a helmet!
    if hasLid then
      drawLid(hx,hy-headRy-2.5,8.5)
    end

    -- Expressive paws & props!
    if action=="caught" then
      -- Both paws raised high in pure innocence!
      for d=-1,1,2 do
        seg(bx+d*6,bodyY-1,bx+d*10,hy-4,1.1)
        oval(bx+d*10,hy-5,1.8,1.5)
      end
      if age<18 then if hy-16<2 then stamp(hx+14,math.max(2,hy-11),BANG) else stamp(hx-1,hy-16,BANG) end end
    elseif action=="heist" and hasLoot then
      -- Holding giant shiny donut overhead!
      for d=-1,1,2 do seg(bx+d*6,bodyY-2,hx+d*4,hy-7,1.0) end
      oval(hx,hy-10.5,4.2,3.4); oval(hx,hy-10.5,1.6,1.3,"0")
    elseif action=="chitter" then
      -- Waving both paws wildly while chittering on the trash can!
      for d=-1,1,2 do
        local wv=sin(frame*0.85+d*pi)*4
        seg(bx+d*6,bodyY-1,bx+d*11,bodyY-5+wv,1.0)
      end
      if frame%6<4 then
        local by=math.max(opts.no_sky and 13 or 1,hy-9)
        stamp(hx+11,by,BANG)
        stamp(hx+15,by,QMARK)
      end
    elseif action=="cotton" then
      -- Holding cotton candy -> dunking in puddle -> empty betrayed paws!
      local reach=age<17 and 10 or 14
      local py=age<17 and (bodyY-2) or (age<31 and (ground-3+sin(frame*0.9)*1.5) or (bodyY+1))
      seg(bx+6,bodyY,bx+reach,py,1.0)
      if age<29 then
        -- Fluffy white-cored cotton candy shrinks rapidly once dunked!
        local r=age<17 and 4.2 or clamp(4.2-(age-17)*0.34,0.8,4.2)
        oval(bx+reach+2,py-2,r,r*0.85)
        if r>2 then oval(bx+reach+2,py-2,r-1.3,r*0.85-1.2,"0") end
      else
        -- Horrified betrayal question mark!
        if hy-15<2 then stamp(hx+11,math.max(2,hy-8),QMARK) else stamp(hx-1,hy-15,QMARK) end
      end
    elseif action=="wash" then
      -- Rapidly scrubbing tiny paws together over the puddle!
      local rub=sin(frame*1.1)*2
      seg(bx+5,bodyY,bx+11,bodyY+2+rub,1.0)
      seg(bx+5,bodyY+2,bx+11,bodyY+3-rub,1.0)
      if frame%8<4 then stamp(bx+11,bodyY-5,SPARK) end
    elseif action=="snooze" then
      -- Cozy ringed tail wrapped right across the front like a blanket!
      drawRingTail(bx-8,bodyY+2,16,2,10)
      stamp(hx+9,hy-7-(frame%16)*0.4,ZZZ)
    else
      -- Normal walking / peeking paws
      for d=-1,1,2 do
        local sw=abs(vx)>0.15 and sin(stride+d*pi)*2.5 or 0
        seg(bx+d*6,bodyY,bx+d*8+sw,bodyY+4,0.9)
      end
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
    {text="BANDIT",x=8,y=2},
    {text=caption,x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Bandit",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return pinText or caption end,
  render=function(e) update(e); return view() end,
}
