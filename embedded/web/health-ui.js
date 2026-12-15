(function(root){
  'use strict';
  const checks={
    chip:['Chip information','The detected chip revision is available.','Restart and check the exact board model.','updates'],
    firmware_compatibility:['Board compatibility','Firmware is compared with the detected chip.','Install firmware for the exact Micro, Mini or Plus board.','updates'],
    psram:['PSRAM','External memory required by the display is available.','Check the board and restart.','restart'],
    display:['Display','Display initialization and the latest flush state.','Check the display connection and restart.','display'],
    touch:['Touch controller','The touch controller initialized. This does not test every touch position.','Check the touch connection and restart.','display'],
    sd:['SD card','The card is mounted.','Insert a FAT32 card and check its connection.','updates'],
    storage_space:['Free SD space','Warns below 64 MiB; critical below 4 MiB.','Free space on the SD card before updating content.','updates'],
    required_files:['Required catalog files','Required indexes and data files can be opened and read.','Check or repair Liveries & Catalogs.','updates'],
    aircraft_catalog:['Aircraft catalog','The aircraft catalog is present and readable.','Check or repair Liveries & Catalogs.','updates'],
    airline_catalog:['Airline catalog','The airline catalog is present and readable.','Check or repair Liveries & Catalogs.','updates'],
    livery_manifest:['Livery manifest','The manifest and image index are available.','Check or repair Liveries & Catalogs.','updates'],
    asset_integrity:['Full image integrity scan','Not run here. Installations verify their files; this check does not scan every image.','Use the verified content update if an image is missing.','updates'],
    configuration:['Saved settings','Checks the supported settings schema and values.','Review and save your settings.','location'],
    location:['Radar location','Coordinates are checked locally and excluded from diagnostics.','Choose a place or enter coordinates.','location'],
    timezone:['Timezone','The selected timezone has a supported time rule.','Choose your local timezone.','location'],
    map_configuration:['Map settings','Checks whether the selected map style has its required key.','Review the map style and its CARTO or Stadia key.','display'],
    wifi:['Wi-Fi','Wi-Fi connection and signal are separate from provider status.','Open Wi-Fi setup and check signal strength.','connection'],
    ip:['Network address','Checks that the connected device has an address.','Check Wi-Fi and your router.','connection'],
    gateway:['Gateway reachability','No gateway ping is sent by this audit. A configured gateway alone is not proof of reachability.','Check your router if Internet access fails.','connection'],
    dns:['DNS resolution','No independent resolver probe is sent. Normal provider requests are observed separately.','Check your router DNS settings if provider requests fail.','connection'],
    internet:['Internet response','An HTTP response was observed during a normal provider request.','Check Internet access; no extra provider requests are sent by this check.','connection'],
    provider:['ADS-B provider','HTTP status from the normal ADS-B request.','Wait for the next normal refresh or check Internet access.','connection'],
    provider_data:['Valid ADS-B data','A successful empty response is valid. Zero aircraft is not an error.','Check provider status and retry at the normal refresh interval.','connection'],
    data_freshness:['Data age','Warns after three configured refresh intervals.','Wait for the next refresh or check the connection.','connection'],
    time:['Time synchronization','The device clock has a valid synchronized time.','Check Internet access and the timezone.','connection'],
    memory:['Available memory','The SDK low-water sum combines different memory regions, possibly at different times. Observed samples can miss brief peaks. Neither proves a memory leak.','If problems persist, export diagnostics before restarting.','restart']
  };
  const statuses=new Set(['PASS','WARNING','FAIL','NOT TESTED','NOT APPLICABLE']);
  const statusClass=s=>s==='PASS'?'healthy':s==='WARNING'?'warning':s==='FAIL'?'error':'unknown';
  const number=value=>typeof value==='number'&&Number.isFinite(value);
  const bytes=value=>!number(value)?'Not measured':value>=1048576?(value/1048576).toFixed(1)+' MiB':(value/1024).toFixed(1)+' KiB';
  const duration=value=>!number(value)?'Not measured':value>=3600?Math.floor(value/3600)+' h '+Math.floor(value%3600/60)+' min':value>=60?Math.floor(value/60)+' min '+Math.floor(value%60)+' s':Math.floor(value)+' s';
  function nightLabel(v){
    if(v.night_enabled===false)return 'Disabled';
    if(v.night_enabled!==true)return 'Not measured';
    if(v.night_time_valid===false)return 'Waiting for valid device time';
    if(v.night_time_valid!==true)return 'Not measured';
    if(v.night_mode==='dim'&&(v.night_scheduled==='sleep'||v.night_scheduled==='clock'))return 'Temporarily awake (dimmed)';
    return ({off:'Enabled · inactive',dim:'Dimmed',sleep:'Sleeping',clock:'Clock only'})[v.night_mode]||'Not measured';
  }
  function validate(report){
    if(report?.schema!==1||!['planeslate-health','planeslate-diagnostics'].includes(report.kind)||!['micro_360','micro_480','micro_466','micro_240','mini_800','plus_1280'].includes(report.device?.product)||!Array.isArray(report.audit?.checks)||report.audit.checks.length>32||!Array.isArray(report.events)||report.events.length>16)throw Error('Health information is not available yet.');
    for(const row of report.audit.checks)if(!Object.hasOwn(checks,row.id)||!statuses.has(row.status))throw Error('Invalid system check.');
    return report;
  }
  function describe(row){const entry=checks[row.id];return {label:entry[0],description:entry[1],suggestion:entry[2],target:entry[3],status:row.status};}
  function render(target,data,{onAction=()=>{},localNetwork={}}={}){
    validate(data);const doc=target.ownerDocument;
    const make=(tag,text,className)=>{const el=doc.createElement(tag);if(text!==undefined)el.textContent=String(text);if(className)el.className=className;return el;};
    target.replaceChildren();
    const overall=make('p',data.audit.completed?'Last system check: '+data.audit.status:'Waiting for the first system check','health-badge '+statusClass(data.audit.status));overall.setAttribute('role','status');target.append(overall);
    target.append(make('p',data.audit.completed?'Triggered by '+data.audit.trigger.replaceAll('_',' ')+' · device uptime '+duration(data.audit.at_ms/1000):'The first check runs after setup and the first normal data request, or after 90 seconds.','hint'));
    const counts=status=>data.audit.checks.filter(row=>row.status===status).length;
    target.append(make('p',counts('FAIL')+' errors · '+counts('WARNING')+' warnings · '+counts('NOT TESTED')+' not tested','hint'));
    const grid=make('div',undefined,'health-grid');target.append(grid);
    const card=(title,rows)=>{const section=make('section',undefined,'health-panel');section.append(make('h3',title));const list=make('dl');for(const [label,value]of rows){list.append(make('dt',label),make('dd',value??'Not measured'));}section.append(list);grid.append(section);};
    const {device:d,memory:m,storage:s,network:n,adsb:a,display:v,ogn:o}=data;
    if(o)card('Open Glider Network',[
      ['APRS connection',o.connection],['Active aircraft',o.active],
      ['Last aircraft packet',duration(o.last_position_age_seconds)],
      ['Reconnects',o.reconnects],['Parser errors',o.parser_errors],
      ['DDB cache',o.directory_ready?'Ready':'Unavailable'],
      ['Last DDB refresh',duration(o.directory_age_seconds)],['Status',o.error||'—']
    ]);
    card('Device',[['Model',({'micro_360':'PlaneSlate Micro','micro_480':'PlaneSlate Micro · 2.8″','micro_240':'PlaneSlate Micro \u00b7 1.28\u2033 Touch','micro_466':'PlaneSlate Micro · 1.75″ AMOLED','mini_800':'PlaneSlate Mini','plus_1280':'PlaneSlate Plus'})[d.product]],['Firmware',d.firmware],['Assets',s.asset_version||'Not recorded'],['Uptime',duration(d.uptime_ms/1000)],['Last restart (estimated UTC)',number(d.estimated_restart_utc)?new Date(d.estimated_restart_utc*1000).toISOString():'Not measured'],['Restart reason',d.restart_reason?.replaceAll('_',' ')],['Boots / crashes since Health setup',`${d.boot_count??'—'} / ${d.crash_count??'—'}`],['Chip revision',d.chip_revision],['Free OTA slot space',bytes(d.ota_free_bytes)]]);
    card('Memory',[['Status',m.status],['Free internal',bytes(m.free_bytes)],['Lowest observed free internal',bytes(m.sampled_minimum_bytes)],['Observed at uptime',number(m.sampled_minimum_at_ms)?duration(m.sampled_minimum_at_ms/1000):'Not measured'],['Observation',m.sampled_minimum_phase==='web_status'?'While building WebUI status':m.sampled_minimum_phase==='periodic'?'Periodic sample':'Not measured'],['Memory samples',m.sample_count??'Not measured'],['SDK low-water sum (conservative)',bytes(m.minimum_bytes)],['Largest free block',bytes(m.largest_block_bytes)],['Internal usage',number(m.total_bytes)&&m.total_bytes>0&&number(m.free_bytes)?Math.round(100*(1-m.free_bytes/m.total_bytes))+'%':'Not measured'],['Free PSRAM',bytes(m.psram_free_bytes)],['PSRAM low-water sum',bytes(m.psram_minimum_bytes)]]);
    grid.append(make('p','The SDK low-water sum combines separate regions and may combine different times. Observed samples can miss brief peaks; WebUI status samples include its JSON buffers.','hint'));
    card('Storage',[['SD card',s.measured?(s.mounted?'Mounted':'Unavailable'):'Not checked'],['Capacity',bytes(s.total_bytes)],['Free space',bytes(s.free_bytes)],['Livery files',bytes(s.livery_bytes)],['Map cache (RAM)',bytes(s.cache_bytes)],['Catalog version',s.catalog_version||'Not recorded'],['Last content update state',s.asset_update]]);
    card('Network',[['Wi-Fi',n.connected?'Connected':'Disconnected'],['SSID (local only)',localNetwork.ssid||'—'],['Address (local only)',localNetwork.address||'—'],['Signal',number(n.rssi_dbm)?n.rssi_dbm+' dBm':'Not measured'],['Connected for',duration(n.connected_seconds)],['Reconnects / disconnects',`${n.reconnect_count} / ${n.disconnect_count}`],['Last disconnect reason',n.last_disconnect_reason??'None recorded']]);
    card('ADS-B',[['Last requested provider',a.provider==='adsb_fi'?'adsb.fi (fallback)':'ADSB.lol'],['Last response',a.response_observed===false?'Waiting for the first response':a.requests?(a.valid_response?'Valid data':'Request failed or no valid data'):'Not requested yet'],['HTTP / TLS',`${a.http_status} / ${a.tls_error}`],['Aircraft',a.aircraft_count],['Data age',duration(a.data_age_seconds)],['Consecutive errors',a.consecutive_errors],['Response time',number(a.response_ms)?a.response_ms+' ms':'Not measured'],['Normal refresh interval',duration(a.refresh_seconds)]]);
    const pages=v.mode==='tracking'?['Flight','Track','Flight info','Clock']:['Aircraft','Radar','Statistics','Clock'];
    card('Display',[['Initialization',v.initialized==null?'Not measured':v.initialized?'Ready':'Failed'],['Current page',pages[v.page]||'Unknown'],['Mode',v.mode],['Brightness',v.brightness_percent+'%'],['Sleep',v.sleeping?'Sleeping':'Awake'],['Night mode',nightLabel(v)],['Last render',number(v.last_render_us)?(v.last_render_us/1000).toFixed(1)+' ms':'Not measured'],['Mean render',number(v.mean_render_us)?(v.mean_render_us/1000).toFixed(1)+' ms':'Not measured'],['Render errors',v.render_errors]]);
    const details=make('details',undefined,'health-checks');details.append(make('summary','System checks ('+data.audit.checks.length+')'));target.append(details);
    for(const row of data.audit.checks){const check=describe(row),item=make('div',undefined,'health-check');item.append(make('strong',check.label),make('span',check.status,'health-badge '+statusClass(check.status)),make('p',check.description,'hint'));
      if(row.status==='WARNING'||row.status==='FAIL'){item.append(make('p',check.suggestion));const button=make('button','Open '+(check.target==='updates'?'Updates':check.target));button.type='button';button.addEventListener('click',()=>onAction(check.target));item.append(button);}details.append(item);}
    const events=make('details');events.append(make('summary','Recent events · last '+data.events.length+' (this boot)'));
    for(const event of data.events)events.append(make('p',duration(event.at_ms/1000)+' · '+String(event.event).replaceAll('_',' ')+' · '+event.status,'hint'));
    target.append(events,make('p','These checks reuse normal device activity. No extra ADS-B queries or automatic repairs. Missing measurements stay marked as not tested. Storage sizes do not require a continuous directory scan.','hint'));
  }
  root.PlaneSlateHealth={validate,describe,render,bytes,duration,statusClass};
  if(typeof module!=='undefined')module.exports=root.PlaneSlateHealth;
})(globalThis);
