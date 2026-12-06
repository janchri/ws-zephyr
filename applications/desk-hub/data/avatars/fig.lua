-- Name: Fig
-- A little fruit bat plays tag with a firefly.
local W,Z=100,4
local H=math.min(60,(hub.height-44)//Z)
local sin,cos,pi=math.sin,math.cos,math.pi
local function round(v) return math.floor(v+0.5) end
local function clamp(v,a,b) return math.max(a,math.min(b,v)) end
local frame,age,state=0,0,"chase"
local calm,pinned,customCap=false,nil,nil
local x,y,vx,vy=27,H*0.43,0,0
local lampX,lampY,glow=68,H*0.58,0
local caught,phase,embeddedMode,focusX=0,0,false,nil
local function pose(s) state,age=s,0 end
local function nextLight()
  lampX=x<50 and 71 or 26
  lampY=H*(0.47+0.13*sin(frame*0.7))
end
local function light()
  return lampX+3*cos(frame*0.12),lampY+2*sin(frame*0.16)
end
local function set_mood(m,text)
  customCap=text
  if m=="calm" then calm=true; pinned=nil; pose("perch")
  elseif m=="lively" then calm=false; pinned=nil; customCap=nil; nextLight(); pose("chase")
  elseif m=="idle" or not m then calm=false; pinned=nil; customCap=nil; nextLight(); pose("chase")
  elseif m=="sleep" or m=="rain" then pinned=m; pose("perch")
  elseif m=="cheer" then pinned=m; glow=14; pose("twirl")
  elseif m=="alert" or m=="hurry" then pinned=m; pose("chase")
  elseif m=="chase" or m=="twirl" or m=="perch" or m=="hang" then calm=false; pinned=nil; if m=="twirl" then glow=14 end; pose(m) end
end
local function update(e,ctx)
  if e~="tick" then return end
  ctx=ctx or {}
  embeddedMode=ctx.embedded or false
  focusX=ctx.focus_x
  frame,age=frame+1,age+1
  local tx,ty=light()
  if ctx.no_props and (state=="perch" or state=="hang") then
    pose("chase")
  end
  if focusX and (state=="chase" or state=="twirl") then
    local fx=clamp(focusX,20,68)
    if state=="chase" then
      tx=fx+8*cos(frame*0.18)
      ty=pinned=="alert" and (H*0.36+3*sin(frame*0.45)) or (H*0.52+5*sin(frame*0.22))
    end
  end
  if state=="chase" then
    if not focusX and (x-tx)^2+(y-ty)^2<30 then
      caught=caught+1; glow=14; pose("twirl")
    elseif focusX and age>=44 and (pinned=="cheer" or (not pinned and caught%2==0)) then
      caught=caught+1; glow=14; pose("twirl")
    elseif focusX and not pinned and age>=70 and not ctx.no_props then
      caught=caught+1; pose("perch")
    end
  elseif state=="twirl" then
    tx=(focusX and clamp(focusX,20,66) or x)+10*cos(age*pi/12)
    ty=(focusX and H*0.44 or y)-8*sin(age*pi/12)
    if age>=24 then
      if pinned=="cheer" then glow=14; pose(caught%2==0 and "chase" or "twirl"); caught=caught+1
      elseif calm and not ctx.no_props then pose("perch")
      elseif not pinned and caught%3==0 and not ctx.no_props then pose("perch")
      else nextLight(); pose("chase") end
    end
  elseif state=="perch" then
    tx,ty=23,12
    if math.abs(x-tx)+math.abs(y-ty)<2 then pose("hang") end
  elseif state=="hang" then
    local napLen=calm and 140 or 26
    if pinned~="sleep" and pinned~="rain" and age>=napLen then nextLight(); pose("chase") end
    return
  end
  local dx,dy=tx-x,ty-y
  local boost=pinned=="alert" and 1.55 or pinned=="hurry" and 1.35 or 1
  vx=vx+(clamp(dx*0.21,-2.3*boost,2.3*boost)-vx)*0.25
  vy=vy+(clamp(dy*0.23,-1.7*boost,1.7*boost)-vy)*0.26
  x,y=clamp(x+vx,16,84),clamp(y+vy,11,H-10)
  phase=phase+(pinned=="alert" and 0.78 or 0.52)+math.abs(vy)*0.08
  glow=math.max(0,glow-1)
end
local moodText={chase="Firefly tag",twirl="Got you!",perch="Back to the branch",hang="Upside-down nap"}
local embedText={chase="Swooping around!",twirl="Victory loop!",perch="Taking a perch",hang="Upside-down nap"}
local function curCaption()
  local mt=(embeddedMode and focusX) and embedText or moodText
  return customCap or (calm and state=="hang" and "Calm nap" or mt[state])
end
local function draw_into(rows,opts)
  opts=opts or {}
  H=#rows
  local cols=opts.cols or #rows[1]
  local yOff=opts.no_sky and 12 or 0
  local minY=opts.no_sky and 24 or 11
  local fx=opts.no_sky and clamp(x,18,60) or x
  local fy=clamp(y+yOff,minY,math.max(minY+1,H-9))
  local function span(py,a,b,ink)
    py,a,b=round(py),math.max(1,round(a)),math.min(cols,round(b))
    if rows[py] and a<=b then rows[py]=rows[py]:sub(1,a-1)..string.rep(ink or "1",b-a+1)..rows[py]:sub(b+1) end
  end
  local function oval(cx,cy,a,b,ink)
    for i=math.ceil(cy-b),math.floor(cy+b) do
      local r=a*math.sqrt(math.max(0,1-((i-cy)/b)^2))
      span(i,cx-r,cx+r,ink)
    end
  end
  -- Forked roost (shifted below app header text when no_sky; hidden on open pitch when no_props).
  if not opts.no_props then
    local by0=opts.no_sky and 15 or 3
    for i=1,28 do
      local by=by0+0.10*i
      span(by,i,i); span(by+1,i,i)
      if i<9 then span(by0+8-i*0.6,i,i+1) end
    end
  end
  if not opts.no_sky then
    oval(89,9,4,4); oval(91,8,3.7,3.7,"0")
    for i=1,8 do span(3+i*11%(H-8),6+i*17%89,6+i*17%89) end
  end
  local lx,ly=light()
  if opts.no_sky then lx=clamp(lx,18,64) end
  ly=clamp(ly+yOff,minY,math.max(minY+1,H-10))
  if (not (embeddedMode and focusX)) and (state=="chase" or glow>0) then
    local radius=glow>0 and (14-glow)*0.46+2 or 2+sin(frame*0.4)
    for d=-1,1,2 do
      span(ly,lx+d*radius,lx+d*radius); span(ly+d*radius,lx,lx)
    end
    span(ly,lx,lx)
  end
  local hanging=state=="hang"
  local bob=hanging and 0 or 0.6*sin(phase)
  local bank=hanging and 0 or vx*0.13
  for d=-1,1,2 do
    if hanging then
      oval(fx+d*2,fy+0.5,2.5,5)
      span(fy-5,fx+d*2,fx+d*2); span(fy-6,fx+d*2,fx+d*2)
    else
      -- Span each wing from shoulder to tip. Three scallops form the membrane.
      local width=12+2*cos(phase)
      for j=2,math.ceil(width) do
        local u=math.min(j/width,1)
        local arch=-4*sin(u*pi)
        local top=fy+bob+arch+u*(8*sin(phase)+bank*d*9)-1.5
        local scallop=1-math.abs(sin(pi*u*3))
        local depth=(1-u)^0.6*(5.5+5*scallop)
        local px=fx+d*j
        for k=round(top),round(top+depth) do span(k,px,px) end
        if u>0.23 and u<0.56 then span(top+2,px,px,"0") end
      end
    end
  end
  local flip=hanging and -1 or 1
  local cy=fy+bob
  oval(fx,cy+flip,4,4.5)
  for d=-1,1,2 do
    for i=0,3 do
      local cx=fx+d*(2+i*0.45)
      span(cy-flip*(2+i),cx-(3-i)*0.5,cx+(3-i)*0.5)
    end
    oval(fx+d*1.8,cy-flip,1,1.15,"0")
  end
  span(cy+flip,fx-1,fx+1,"0")
  if hanging then span(cy+6,fx+6,fx+8); span(cy+7,fx+7,fx+7); span(cy+8,fx+6,fx+8)
  elseif pinned=="alert" and frame%6<4 then
    span(cy-8,fx+7,fx+8); span(cy-7,fx+7,fx+8); span(cy-6,fx+7,fx+8); span(cy-4,fx+7,fx+8)
  end
  return rows
end
local function draw(opts)
  opts=opts or {}
  local cols,scale=opts.cols or W,opts.scale or Z
  local x0,y0=opts.x or 0,opts.y or 24
  H=opts.rows or math.min(60,(hub.height-y0-20)//scale)
  local rows={}
  for i=1,H do rows[i]=string.rep("0",cols) end
  draw_into(rows,opts)
  return {type="grid",x=x0,y=y0,cols=cols,rows=H,scale=scale,cells=table.concat(rows)}
end
local function view()
  return {
    draw(),
    {text="FIG",x=8,y=2},
    {text=curCaption(),x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Fig",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x),y=round(y)} end,
  caption=curCaption,
  render=function(e) update(e); return view() end,
}
