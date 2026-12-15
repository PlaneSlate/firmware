/* Shared browser search: bounded Photon requests and an offline fallback. */
(function(root) {
  'use strict';
  const endpoint = 'https://photon.komoot.io/api/';
  async function bounded(promise,signal,timeout) {
    let timer,abort;
    const deadline=new Promise((resolve,reject)=>{
      abort=()=>reject(new DOMException('Search cancelled','AbortError'));
      timer=setTimeout(()=>reject(Error('Place search timed out')),timeout);
      signal?.addEventListener('abort',abort,{once:true});if(signal?.aborted)abort();
    });
    try{return await Promise.race([promise,deadline]);}
    finally{clearTimeout(timer);signal?.removeEventListener('abort',abort);}
  }
  function photonRows(data) {
    if (!Array.isArray(data?.features)) throw Error('Invalid place response');
    const rows = [], seen = new Set();
    for (const feature of data.features.slice(0, 20)) {
      const p=feature.properties, coordinates=feature.geometry?.coordinates;
      if (!p || feature.geometry?.type !== 'Point' || !Array.isArray(coordinates)) continue;
      const [lon,lat]=coordinates;
      if (!Number.isFinite(lat)||!Number.isFinite(lon)||Math.abs(lat)>90||Math.abs(lon)>180) continue;
      const name=p.name||p.city||p.locality;
      if (typeof name!=='string'||!name.trim()||name.length>160) continue;
      const country=typeof p.countrycode==='string'?p.countrycode.toUpperCase():p.country;
      const region=[p.state,country].filter(v=>typeof v==='string'&&v.length<=120).join(', ');
      const key=name+'|'+lat+'|'+lon;if(seen.has(key))continue;seen.add(key);
      let timezone='';try{if(root.PlaneSlateTimezone)timezone=root.PlaneSlateTimezone(lat,lon);}catch{}
      rows.push([name,region,lat,lon,timezone]);
    }
    return rows;
  }
  class Search {
    constructor({fetcher=(...args)=>fetch(...args),timeout=12000,airportTimeout=65000}={}) {
      this.fetcher=fetcher;this.timeout=timeout;this.airportTimeout=airportTimeout;this.cache=new Map();this.lastRequest=0;this.cooldown=0;
    }
    async search(query,{signal,airports,offline}={}) {
      query=String(query).trim();if(query.length<2||query.length>80)return {rows:[],source:'offline'};
      const cancelled=()=>{if(signal?.aborted)throw new DOMException('Search cancelled','AbortError');};
      cancelled();
      if (/^[a-z0-9]{3,4}$/i.test(query) && airports) {
        // Resolve possible IATA/ICAO codes before general city search, even
        // when the first local lookup is slow. A failed lookup cannot prove
        // that a code is unknown; surface the failure instead of city results.
        const rows=await bounded(airports(query,signal),signal,this.airportTimeout);cancelled();
        if(!Array.isArray(rows))throw Error('Invalid airport search response');
        const exact=rows.filter(row=>Array.isArray(row)&&[row[5],row[6]].some(code=>String(code||'').toLowerCase()===query.toLowerCase()));
        if(exact.length)return {rows:exact,source:'offline'};
      }
      const key=query.toLowerCase();
      if(this.cache.has(key))return {rows:this.cache.get(key),source:'online'};
      if(Date.now()>=this.cooldown) {
        const controller=new AbortController(),abort=()=>controller.abort();
        signal?.addEventListener('abort',abort,{once:true});
        const timer=setTimeout(abort,this.timeout);
        try {
          // At most one outgoing request per second in this browser instance.
          const delay=Math.max(0,1000-(Date.now()-this.lastRequest));
          if(delay)await new Promise(resolve=>setTimeout(resolve,delay));
          cancelled();if(controller.signal.aborted)throw Error('Place search timed out');
          this.lastRequest=Date.now();
          const response=await this.fetcher(endpoint+'?q='+encodeURIComponent(query)+'&limit=10&layer=city&layer=locality',
            {signal:controller.signal,credentials:'omit',referrerPolicy:'no-referrer'});
          if(!response.ok){if(response.status===429)this.cooldown=Date.now()+30000;throw Error('Online place search unavailable');}
          const rows=photonRows(await response.json());cancelled();
          if(rows.length){this.cache.set(key,rows);if(this.cache.size>32)this.cache.delete(this.cache.keys().next().value);return {rows,source:'online'};}
        } catch(error) {
          cancelled();
        } finally {clearTimeout(timer);signal?.removeEventListener('abort',abort);}
      }
      cancelled();const rows=await bounded(offline(query),signal,65000);cancelled();return {rows,source:'offline'};
    }
  }
  // Download each local catalog once. Parsing/filtering happens on the user's
  // browser, rather than decompressing 235,000 cities on the device per query.
  class Catalogs {
    constructor({fetcher=(...args)=>fetch(...args),timeout=60000}={}) {
      this.fetcher=fetcher;this.timeout=timeout;this.pending=new Map();
    }
    load(kind) {
      if(!this.pending.has(kind)) {
        const controller=new AbortController();
        const timer=setTimeout(()=>controller.abort(),this.timeout);
        const promise=(async()=>{
          try {
            const response=await this.fetcher('/'+kind+'.json',{signal:controller.signal,credentials:'same-origin'});
            if(!response.ok)throw Error('Local places unavailable');
            const rows=await response.json();
            if(!Array.isArray(rows)||rows.length>400000||rows.some(row=>!Array.isArray(row)||row.length<5||typeof row[0]!=='string'||typeof row[1]!=='string'||!Number.isFinite(row[2])||!Number.isFinite(row[3])||Math.abs(row[2])>90||Math.abs(row[3])>180))throw Error('Invalid local places');
            return rows.map(row=>({row,key:[0,1,5,6,7].map(i=>typeof row[i]==='string'?row[i]:'').join(' ').normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase()}));
          } finally {clearTimeout(timer);}
        })();
        this.pending.set(kind,promise);
        promise.catch(()=>this.pending.delete(kind));
      }
      return this.pending.get(kind);
    }
    async search(query,{airportsOnly=false}={}) {
      const words=String(query).normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase().trim().split(/\s+/);
      const airports=await this.load('airports');
      const exact=airports.filter(({row})=>[row[5],row[6]].some(code=>String(code||'').toLowerCase()===words.join(' '))).map(({row})=>row);
      if(exact.length)return exact.slice(0,20);
      const result=[];
      for(const {row,key} of airports)if(words.every(word=>key.includes(word))){result.push(row);if(result.length===20)return result;}
      if(!airportsOnly)for(const {row,key} of await this.load('cities'))if(words.every(word=>key.includes(word))){result.push(row);if(result.length===20)break;}
      return result;
    }
  }
  root.PlaneSlatePlaces={Search,Catalogs,photonRows};
  if(typeof module!=='undefined')module.exports=root.PlaneSlatePlaces;
})(globalThis);
