-- Name: Ember
-- Each pose plays to completion.
local moves={
  {"front",22,"Whisker inspection"}, {"walk",64,"On patrol"},
  {"duck",24,"Under the fern"}, {"tall",28,"On tiptoes"},
  {"fly",60,"Wing stretch"}, {"fire",44,"One giant sneeze!"},
  {"sulk",22,"Singed my snack..."}, {"eat",30,"Found a berry"},
  {"purr",28,"Chin scratches"}, {"dance",45,"Dragon jig"},
  {"sleep",35,"A little snooze"}
}
local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText,moodAlt=false,nil,nil,0
local moodMap={
  cheer={{"dance",45,"Dragon jig"},{"purr",28,"Happy scales!"}},
  rain={{"sulk",28,"Rainy scales..."},{"duck",24,"Staying dry..."}},
  hurry={{"fly",50,"On the wing!"},{"walk",40,"Quick patrol!"}},
  alert={{"fire",44,"One giant sneeze!"},{"tall",28,"Heads up!!"}},
  sleep={{"sleep",40,"A little snooze"}},
}
local ambKeep={front=true,walk=true,purr=true,dance=true,fly=true}
local x,target,velocity,yaw,height,lift,stride=49,49,0,0,1,0,0
local sin,abs=math.sin,math.abs
local function round(n) return math.floor(n+0.5) end
local function choose(name,frames,label,destination)
  action,duration,caption,age=name,frames,label,0
  target=destination or x
end
local function pickMood(m)
  local list=moodMap[m]
  moodAlt=moodAlt+1
  return list[(moodAlt-1)%#list+1]
end
local function set_mood(m,text)
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("sleep",140,text or "Calm snooze",x)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then calm=false; pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=pickMood(m)
    local roam=mm[1]=="walk" or mm[1]=="fly"
    choose(mm[1],mm[2],text or mm[3],roam and (x<46 and 62 or 26) or x)
  else
    for _,mv in ipairs(moves) do if mv[1]==m then calm=false; pinned=nil; pinText=text; choose(m,80,text or mv[3],x); return end end
  end
end
local function animate(e,ctx)
  if e=="tick" then
    ctx=ctx or {}
    frame,age=frame+1,age+1
    if age>=duration then
      if pinned and moodMap[pinned] then
        local mm=pickMood(pinned)
        local roam=mm[1]=="walk" or mm[1]=="fly"
        local dest=ctx.focus_x and math.max(24,math.min(64,ctx.focus_x)) or (roam and (x<46 and 62 or 26) or x)
        choose(mm[1],mm[2],pinText or mm[3],dest)
      elseif calm and action~="sleep" then
        choose("sleep",140,"Calm snooze",ctx.focus_x and math.max(24,math.min(64,ctx.focus_x)) or x)
      else
        local move
        for _=1,#moves do
          visit=visit%#moves+1
          move=moves[visit]
          if (not ctx.ambient or ambKeep[move[1]]) and (not ctx.embedded or move[1]~="eat") then break end
        end
        local roam=move[1]=="walk" or move[1]=="fly"
        local dest=ctx.focus_x and math.max(24,math.min(64,ctx.focus_x)) or (roam and (x<46 and 62 or 26))
        choose(move[1],move[2],move[3],dest)
      end
    end
    if ctx.focus_x then target=math.max(24,math.min(64,ctx.focus_x)) end
    local delta=target-x
    local speed=action=="fly" and 1.5 or 0.95
    velocity=velocity+(math.max(-speed,math.min(speed,delta*0.17))-velocity)*0.25
    x=x+velocity
    stride=stride+abs(velocity)*0.46
    local facing=abs(delta)>1 and (delta>0 and 1 or -1) or 0
    if ctx.focus_x and abs(ctx.focus_x-x)>6 and action~="sleep" then facing=ctx.focus_x>x and 1 or -1
    elseif action=="fire" or action=="eat" then facing=x<44 and 1 or -1 end
    yaw=yaw+(facing-yaw)*0.23
    local low=action=="duck" or action=="eat" or action=="sleep"
    local pose=low and 0.48 or action=="tall" and 1.34 or 1
    height=height+(pose-height)*0.18
    local altitude=action=="fly" and 8+2.5*sin(frame*0.14)
      or action=="dance" and 5*abs(sin(frame*0.26)) or 0
    lift=lift+(altitude-lift)*0.32
  end
end
local function draw_into(grid,opts)
  opts=opts or {}
  local rows=#grid
  local cols=opts.cols or #grid[1]
  local ground=opts.ground or (rows-7)
  local function stamp(px,py,shape)
    for i,line in ipairs(shape) do
      local y=py+i-1
      if y>=1 and y<=rows then
        local left=math.max(1,px); local right=math.min(cols,px+#line-1)
        if left<=right then
          local part=line:sub(left-px+1,right-px+1)
          grid[y]=grid[y]:sub(1,left-1)..part..grid[y]:sub(right+1)
        end
      end
    end
  end
  if not opts.no_floor then stamp(1,ground,{string.rep("1",cols)}) end
  -- Draw the dragon around joint positions, in grid cells. Spans also clip
  -- tips of the tail, wings and breath at the edge of the scene.
  local function span(y,a,b,ink)
    y,a,b=round(y),math.max(1,round(a)),math.min(cols,round(b))
    if grid[y] and b>=a then
      grid[y]=grid[y]:sub(1,a-1)..string.rep(ink or "1",b-a+1)..grid[y]:sub(b+1)
    end
  end
  local function oval(cx,cy,rx,ry,ink)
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
  local happy=action=="purr" or action=="dance"
  local sad=action=="sulk"
  local phase=frame*0.19
  local base=ground-1-lift
  local hip=base-4*height
  local chest=hip-4*height
  local hx=x+yaw*(5+4*(1-height))
  local hy=chest-8*height+0.65*sin(phase)+(sad and 1.5 or 0)
  local inhale,blast=0,0
  if action=="fire" then
    inhale=age<8 and sin(age*math.pi/8) or 0
    blast=math.max(0,math.min(1,(age-7)/3,(32-age)/6))
    hx=hx+yaw*(3*blast-2*inhale)
    hy=hy-1.6*inhale+blast
  end
  -- A tapered tail trails each turn. The tip has the widest swing.
  local side=yaw>=0 and -1 or 1
  local tailDir= -math.max(-1,math.min(1,0.82+yaw*2))
  for i=20,0,-1 do
    local u=i/20
    local tx=x+tailDir*i+3*u*sin(phase*0.65-4*u)
    local ty=hip+3*sin(u*3.5)-7*u*u+4*u*sin(phase-4*u)
    oval(tx,ty,3.8-2.9*u,3.1-2.3*u)
  end
  -- Wing membranes fold against the shoulder and fan out during flight.
  local flap=lift/12+0.65*blast
  for d=-1,1,2 do
    local joint=x+d*(9+6*flap)
    local tip=chest-5-flap*(4+7*sin(phase*1.7))
    tri(x+d*2,chest,joint,tip,joint+d*4,tip+8)
    tri(x+d*2,chest,joint+d*2,tip+6,joint+d,tip+11)
    tri(x+d*2,chest,joint,tip+2,joint,tip+3,"0")
  end
  oval(x,hip-1,7,5)
  oval(x+yaw*2,chest,5+2*inhale,5+inhale)
  oval(x,chest+2,3,3,"0")
  for d=-1,1,2 do
    local step=math.min(1,abs(velocity))*sin(stride)*d
    oval(x+d*4+step,base-1-2*math.max(0,step),2.6,1.3)
    -- Swept horns and the small notch inside each ear.
    local root=hx+d*5
    tri(root-d*2,hy-3,root+d*3,hy-11,root+d*2,hy-3)
    tri(root,hy-1,root+d*6,hy-5,root+d*3,hy+1)
  end
  oval(hx,hy,7,6)
  oval(hx+yaw*5,hy+2,4.6,2.7)
  for d=-1,1,2 do
    if d*yaw> -0.75 then
      local ex=hx+d*3+yaw*2
      if action=="sleep" or frame%55<2 then span(hy,ex-1,ex+1,"0")
      elseif happy then span(hy,ex-1,ex+1,"0"); span(hy+1,ex-1,ex-1,"0")
      else
        oval(ex,hy,1.5,2,"0")
        span(hy,ex+yaw,ex+yaw)
        if sad then
          span(hy-2,ex-1,ex+1)
          span(hy+3,ex+d,ex+d,"0")
        end
      end
    end
  end
  local nose=hx+6*yaw
  span(hy+3,nose-1,nose+1,"0")
  if sad then span(hy+4,nose-2,nose-2,"0"); span(hy+4,nose+2,nose+2,"0") end
  if action=="fire" then
    local d=-side
    local mx,my=hx+d*8,hy+3
    if blast>0 then
      oval(mx-d*2,my+blast*2,3,1)
      -- One continuous plume. Three curling tips split from a white-hot core.
      local maxR=opts.no_sky and 84 or cols
      local reach=math.min(34,(d>0 and maxR-mx or mx-1)-3)
      local length=math.max(0,round(reach*blast))
      for i=0,length do
        local u=i/math.max(1,length)
        local cy=my-7*u*u+u*1.6*sin(i*0.28-age*0.65)
        local width=(1+6*u)*blast
        local px=round(mx)+d*i
        for tongue=-1,1 do
          local tip=0.83+0.13*sin(age*0.34+tongue*2)
          if u<tip then
            local bend=tongue*width*(0.6+u)+u*u*sin(i*0.4-age*0.6+tongue)
            local r=width*math.min(1,(tip-u)*4)
            for py=round(cy+bend-r),round(cy+bend+r) do span(py,px,px) end
          end
        end
        if u>0.08 and u<0.7 then
          local core=sin((u-0.08)*5)*width*0.38
          for py=round(cy-core),round(cy+core) do span(py,px,px,"0") end
        end
      end
    end
    for i=0,5 do
      local life=age-12-i*3
      if life>=0 and life<13 then
        local px=mx+d*(20+i+life*1.2)
        if not opts.no_sky or (px>=2 and px<=84) then
          local py=my-6-i%3*2-life*life*0.065+sin(i+life*0.4)
          span(py,px,px+(life<6 and 1 or 0))
        end
      end
    end
  elseif action=="eat" then
    oval(hx+yaw*10,ground-3,2,2); span(ground-6,hx+yaw*10,hx+yaw*10+1)
  elseif action=="sleep" then stamp(round(hx+10),round(hy-6-sin(phase)),{"111","010","111"})
  end
  if action=="dance" then
    local y0=opts.no_sky and 18 or 4
    local w0=opts.no_sky and 68 or 95
    for i=1,4 do stamp(4+(i*23+age)%w0,y0+(i*7+age//2)%18,{"010","111","010"}) end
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
    {text="EMBER",x=8,y=2},
    {text=caption,x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Ember",interval=100,step=animate,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return caption end,
  render=function(e) animate(e); return view() end,
}
