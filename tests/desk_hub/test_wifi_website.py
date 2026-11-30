# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Exercise the actual website with mocked device responses in headless Chromium."""

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHROMIUM = shutil.which('chromium')


@unittest.skipUnless(CHROMIUM, 'Chromium is required for website interaction checks')
class WifiWebsiteTests(unittest.TestCase):
    def browser(self, supported):
        html = (ROOT / 'applications/desk-hub/data/index.html').read_text()
        mock = r'''
const calls=[];
let scanningReads=0, failConnect=true;
const secureSSID='Cafe "A" & <B>';
let state={enabled:true,connected:true,ssid:'Home',scanning:false,scan_error:0,
 networks:[{ssid:secureSSID,rssi:-40,security:'WPA/WPA2',connectable:true},
 {ssid:'Guest',rssi:-60,security:'Open',connectable:true},
 {ssid:'Enterprise',rssi:-70,security:'Unsupported',connectable:false}]};
window.fetch=async(path,options={})=>{
 calls.push({path,...options});
 let result='',status=200;
 if(path==='/api/device')result={wifi:SUPPORTED,firmware:false};
 else if(path==='/api/templates')result=[{name:'Desk Clock',file:'clock.lua'}];
 else if(path==='/api/templates/clock.lua')result='-- Name: Clock\nreturn {}';
 else if(path==='/api/wifi'){
   result={...state,scanning:scanningReads-->0};
 }else if(path==='/api/wifi/scan'){scanningReads=1;status=202;result='Scan started'}
 else if(path==='/api/wifi/connect'){
   status=failConnect?400:202;result=failConnect?'Invalid credentials':'Network saved. Connecting.';
 }else if(path==='/api/apps')result=Array.from({length:8},(_,id)=>({id,used:false,name:''}));
 return new Response(typeof result==='string'?result:JSON.stringify(result),{status});
};
'''.replace('SUPPORTED', str(supported).lower())
        runner = r'''
(async()=>{
 const check=(condition,message)=>{if(!condition)throw Error(message)};
 const wait=async(test)=>{for(let i=0;i<100;i++){
   if(test())return;await new Promise(r=>setTimeout(r,50))}throw Error('Timed out')};
 try{
 await wait(()=>$('library').children.length===8);
 if(!SUPPORTED){
   check($('wifi-fields').disabled,'Simulator fields enabled');
   check(!calls.some(c=>c.path.startsWith('/api/wifi')),'Simulator accessed host Wi-Fi');
   check($('wifi-state').textContent.includes('simulator'),'Simulator explanation missing');
 }else{
   check($('wifi-state').textContent.includes('Home'),'Current network missing');
   check($('wifi-networks').options[1].value===secureSSID,'SSID changed or sorting wrong');
   check(!$('wifi-networks').querySelector('b'),'SSID injected markup');
   check($('wifi-networks').options[3].disabled,'Unsupported network enabled');
   $('settings-tab').click();await refreshWifi();
   $('wifi-scan').click();await wait(()=>calls.some(c=>c.path==='/api/wifi/scan'));
   await wait(()=>wifiState.scanning);
   check($('wifi-scan').disabled&&$('wifi-connect').disabled,'Scan controls not disabled');
   await wait(()=>!wifiState.scanning&&!wifiBusy);
   check(calls.find(c=>c.path==='/api/wifi/scan').method==='POST','Scan is not a POST');
   showWifi({...state,enabled:false});check($('wifi-fields').disabled,'Wi-Fi off fields enabled');
   showWifi({...state,scan_error:-1});
   check($('wifi-message').classList.contains('error'),'Scan failure hidden');
   showWifi(state);
   $('ssid').value='é'.repeat(20);
   $('wifi-form').dispatchEvent(new Event('submit',{cancelable:true}));
   check(!calls.some(c=>c.path==='/api/wifi/connect'),'Oversized SSID submitted');
   $('wifi-networks').value='Guest';$('wifi-networks').dispatchEvent(new Event('change'));
   check($('ssid').value==='Guest'&&$('password').disabled,'Open network selection failed');
   $('wifi-networks').value=secureSSID;$('wifi-networks').dispatchEvent(new Event('change'));
   check(!$('password').disabled,'Secured network password disabled');
   $('password').value='password&+%';
   const submit=new Event('submit',{cancelable:true});$('wifi-form').dispatchEvent(submit);
   check(submit.defaultPrevented,'Form would leave the page');
   await wait(()=>!wifiBusy);
   check($('wifi-message').classList.contains('error'),'Connect failure hidden');
   check(!$('wifi-connect').disabled,'Cannot retry failed credentials');
   failConnect=false;$('wifi-form').dispatchEvent(new Event('submit',{cancelable:true}));
   await wait(()=>wifiConnecting);
   const request=calls.filter(c=>c.path==='/api/wifi/connect').at(-1);
   const body=new URLSearchParams(request.body);
   check(body.get('ssid')===secureSSID&&body.get('password')==='password&+%',
     'Credentials corrupted');
   check(request.headers['X-Desk-Hub']==='1','Write protection header missing');
   check($('wifi-fields').disabled&&$('password').value==='','Pending connection not handled');
   check(!document.querySelector('a[href="/wifi"],form[action="/wifi"]'),
     'Separate Wi-Fi page remains');
 }
 document.body.dataset.test='passed';
 }catch(error){document.body.dataset.test='failed: '+error.message}
})();
'''.replace('SUPPORTED', str(supported).lower())
        html = html.replace('<script>', '<script>' + mock + '</script><script>', 1)
        html = html.replace('</html>', '<script>' + runner + '</script></html>')
        with tempfile.TemporaryDirectory(prefix='desk-hub-wifi-browser-') as directory:
            page = Path(directory) / 'index.html'
            page.write_text(html)
            result = subprocess.run(
                [
                    CHROMIUM,
                    '--headless',
                    '--no-sandbox',
                    '--disable-gpu',
                    '--disable-dev-shm-usage',
                    '--no-first-run',
                    f'--user-data-dir={directory}/profile',
                    '--virtual-time-budget=12000',
                    '--dump-dom',
                    page.as_uri(),
                ],
                text=True,
                capture_output=True,
                timeout=40,
                check=True,
            )
        self.assertIn(
            'data-test="passed"', result.stdout, result.stdout[-4000:] + result.stderr[-1000:]
        )

    def test_hardware_wifi_controls(self):
        self.browser(True)

    def test_simulator_does_not_access_wifi(self):
        self.browser(False)
