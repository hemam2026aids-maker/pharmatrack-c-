const API = "http://localhost:8080/api";
let batches = [], distributions = [];
const $ = id => document.getElementById(id);
const today = new Date(); today.setHours(0,0,0,0);

async function api(path, options={}) {
  const response = await fetch(API + path, {
    headers: {"Content-Type":"application/json"},
    ...options
  });
  const data = response.headers.get("content-type")?.includes("application/json")
    ? await response.json() : await response.text();
  if (!response.ok) throw new Error(data.error || "Request failed");
  return data;
}
function toast(message) {
  $("toast").textContent = message;
  $("toast").classList.add("show");
  setTimeout(()=>$("toast").classList.remove("show"),2800);
}
function health(batch) {
  if (new Date(batch.expiry_date + "T00:00:00") < today) return "Expired";
  if (batch.available <= 0) return "Out of stock";
  if (batch.quality !== "Passed") return "Needs attention";
  return "Healthy";
}
function render() {
  const total=batches.length, passed=batches.filter(b=>b.quality==="Passed").length;
  const pending=batches.filter(b=>b.quality==="Pending").length;
  const failed=batches.filter(b=>b.quality==="Failed").length;
  const distributed=batches.reduce((s,b)=>s+Number(b.distributed),0);
  $("total").textContent=total; $("passed").textContent=passed;
  $("attention").textContent=pending+failed; $("distributed").textContent=distributed;
  $("donut-total").textContent=total; $("legend-passed").textContent=passed;
  $("legend-pending").textContent=pending; $("legend-failed").textContent=failed;
  const p=total?passed/total*360:0, q=total?pending/total*360:0;
  $("donut").style.background=`conic-gradient(#459f7e 0deg ${p}deg,#e6b65d ${p}deg ${p+q}deg,#d76e70 ${p+q}deg 360deg)`;
  $("quality-alert").textContent=`${pending+failed} batches need quality attention.`;
  const expired=batches.filter(b=>new Date(b.expiry_date+"T00:00:00")<today).length;
  const soon=batches.filter(b=>{const d=(new Date(b.expiry_date+"T00:00:00")-today)/86400000;return d>=0&&d<=30}).length;
  $("expiry-alert").textContent=`${expired} expired · ${soon} expiring within 30 days.`;
  renderBatches(); renderQuality(); renderInventory(); renderSelects(); renderDistributions();
}
function renderBatches() {
  const query=$("search").value.toLowerCase(), status=$("status-filter").value, expiry=$("expiry-filter").value;
  const filtered=batches.filter(b=>{
    const match=(b.batch_code+" "+b.medicine).toLowerCase().includes(query);
    const d=(new Date(b.expiry_date+"T00:00:00")-today)/86400000;
    return match&&(!status||b.quality===status)&&(!expiry||(expiry==="expired"?d<0:d>=0&&d<=30));
  });
  $("batch-rows").innerHTML=filtered.map(b=>`<tr><td><b>${esc(b.batch_code)}</b><small>${esc(b.medicine)}</small></td><td>${b.available} units</td><td>${esc(b.expiry_date)}</td><td><span class="status ${b.quality}">${b.quality}</span></td><td>${health(b)}</td><td><button class="action-btn" data-inspect="${esc(b.batch_code)}">Inspect</button></td></tr>`).join("")||'<tr><td colspan="6">No batches found.</td></tr>';
  $("batch-count").textContent=`Showing ${filtered.length} of ${batches.length} batches`;
  document.querySelectorAll("[data-inspect]").forEach(btn=>btn.onclick=()=>{ $("quality-batch").value=btn.dataset.inspect; showPage("quality"); });
}
function renderQuality() {
  $("quality-rows").innerHTML=batches.map(b=>`<tr><td>${esc(b.batch_code)}</td><td>${esc(b.medicine)}</td><td><span class="status ${b.quality}">${b.quality}</span></td><td>${b.available}</td></tr>`).join("")||'<tr><td colspan="4">No records yet.</td></tr>';
}
function renderInventory() {
  $("inventory-rows").innerHTML=batches.map(b=>`<tr><td>${esc(b.medicine)}</td><td>${esc(b.batch_code)}</td><td>${b.quantity}</td><td>${b.available}</td><td>${esc(b.expiry_date)}</td><td>${health(b)}</td></tr>`).join("")||'<tr><td colspan="6">No inventory yet.</td></tr>';
}
function renderSelects() {
  const all=batches.map(b=>`<option value="${esc(b.batch_code)}">${esc(b.batch_code)} — ${esc(b.medicine)}</option>`).join("");
  const approved=batches.filter(b=>b.quality==="Passed"&&b.available>0).map(b=>`<option value="${esc(b.batch_code)}">${esc(b.batch_code)} — ${esc(b.medicine)} (${b.available} available)</option>`).join("");
  $("quality-batch").innerHTML=all||'<option value="">No batches</option>';
  $("distribution-batch").innerHTML=approved||'<option value="">No approved stock</option>';
}
function renderDistributions() {
  $("distribution-rows").innerHTML=distributions.map(d=>`<tr><td>${esc(d.date)}</td><td>${esc(d.batch_code)}</td><td>${esc(d.destination)}</td><td>${d.units}</td></tr>`).join("")||'<tr><td colspan="4">No distributions recorded yet.</td></tr>';
}
function esc(value) { return String(value??"").replace(/[&<>"']/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c])); }
async function refresh() {
  const [data, dist]=await Promise.all([api("/batches"),api("/distributions")]);
  batches=data; distributions=dist; render();
}
function showPage(page) {
  document.querySelectorAll(".page").forEach(p=>p.classList.toggle("active",p.id===page));
  document.querySelectorAll(".nav-link").forEach(b=>b.classList.toggle("active",b.dataset.page===page));
  const names={overview:["Good day, Administrator ✦","Here's what's happening with your pharmaceutical batches."],batches:["Batch registry","Register, search and manage pharmaceutical batches."],quality:["Quality control","Inspect batches before they are approved for distribution."],inventory:["Inventory","Monitor available quantities and expiry dates."],distribution:["Distribution centre","Dispatch approved stock and maintain distribution history."],reports:["Reports centre","Export batch and distribution records for review."]};
  $("page-title").textContent=names[page][0]; $("page-subtitle").textContent=names[page][1]; $("crumb").textContent=page.toUpperCase();
}
document.querySelectorAll(".nav-link").forEach(b=>b.onclick=()=>showPage(b.dataset.page));
document.querySelectorAll("[data-goto]").forEach(b=>b.onclick=()=>showPage(b.dataset.goto));
$("quick-add").onclick=$("add-batch").onclick=()=>$("batch-dialog").showModal();
$("close-dialog").onclick=$("cancel-dialog").onclick=()=>$("batch-dialog").close();
$("batch-form").onsubmit=async e=>{
  e.preventDefault(); const f=new FormData(e.target), data=Object.fromEntries(f.entries()); data.quantity=Number(data.quantity);
  if(data.expiry_date<=data.manufacture_date){toast("Expiry date must be after manufacture date.");return;}
  try{await api("/batches",{method:"POST",body:JSON.stringify(data)});$("batch-dialog").close();e.target.reset();await refresh();toast("Batch registered successfully.");}
  catch(err){toast(err.message);}
};
$("save-quality").onclick=async()=>{
  try{await api("/quality",{method:"POST",body:JSON.stringify({batch_code:$("quality-batch").value,quality:$("quality-status").value})});await refresh();toast("Inspection status updated.");}
  catch(err){toast(err.message);}
};
$("confirm-distribution").onclick=async()=>{
  const data={batch_code:$("distribution-batch").value,units:Number($("distribution-units").value),destination:$("destination").value.trim()};
  if(!data.batch_code||!data.destination||!Number.isInteger(data.units)||data.units<=0){toast("Enter a batch, valid quantity and destination.");return;}
  try{await api("/distributions",{method:"POST",body:JSON.stringify(data)});$("distribution-units").value="";$("destination").value="";await refresh();toast("Distribution recorded successfully.");}
  catch(err){toast(err.message);}
};
$("search").oninput=renderBatches; $("status-filter").onchange=renderBatches; $("expiry-filter").onchange=renderBatches;
$("export-csv").onclick=()=>window.location.href=API+"/reports.csv";
(async()=>{try{await api("/health");await refresh();}catch(e){toast("C++ backend is not running. Start backend/main.cpp first.");}})();
