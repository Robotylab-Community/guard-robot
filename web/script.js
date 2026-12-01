
const robot = document.getElementById("robotMarker");
const locationValue = document.getElementById("locationValue");


const positions = {
  QR1: { left: "16%", top: "78%" },
  QR2: { left: "16%", top: "7%" },
  QR3: { left: "65%", top: "7%" },
  QR4: { left: "65%", top: "78%" }
};


function moveRobot(name) {
  robot.style.visibility="visible";
  robot.style.left = positions[name].left;
  robot.style.top = positions[name].top;
  locationValue.textContent = name;
  robot.querySelector("span").textContent = "Last QR: " + name;
  addLog("QR", name, "Camera read " + name);
}


document.querySelectorAll(".qr").forEach(b=>{b.disabled=true;b.title="Map positions update from observed QR only";});
const statusValue = document.getElementById("statusValue");
const startButton = document.getElementById("startButton");
const stopButton = document.getElementById("stopButton");
const speedSlider = document.getElementById("speedSlider");
const speedValue = document.getElementById("speedValue");

const route = ["QR1", "QR2", "QR3", "QR4"];
let index = 1;
let timer = null;


function getDelay() {
  return 3000 - Number(speedSlider.value) * 20;
}

function patrolParameters(kind) {
  const speed=Number(document.getElementById('patrolSpeed').value);
  const turn_ms=Number(document.getElementById('patrolTurn').value);
  const leg_ms=Number(document.getElementById('patrolLeg').value)*1000;
  if(!Number.isInteger(speed)||speed<20||speed>90||!Number.isInteger(turn_ms)||turn_ms<100||turn_ms>2000||!Number.isInteger(leg_ms)||leg_ms<1000||leg_ms>30000)
    throw Error('أدخلي السرعة 20–90 ومدة اللفة 100–2000 مللي ثانية والمهلة 1–30 ثانية');
  if(kind==='patrol'&&!document.getElementById('patrolCalibrated').checked)
    throw Error('جرّبي لفة اليمين وحددي خانة المعايرة أولًا');
  return {kind,speed,turn_ms,leg_ms};
}
async function startPatrol(){
  try {await RG.command(patrolParameters('patrol'));document.getElementById('patrolStatus').textContent='بدأت الدورة';}
  catch(e){document.getElementById('patrolStatus').textContent=e.message;}
}
startButton.disabled=false;startButton.textContent='بدء دورة واحدة';startButton.addEventListener('click',startPatrol);
document.getElementById('patrolTest').addEventListener('click',async()=>{
  try {await RG.command(patrolParameters('turn_test'));document.getElementById('patrolStatus').textContent='اختبار اليمين قيد التنفيذ';}
  catch(e){document.getElementById('patrolStatus').textContent=e.message;}
});
for(const id of ['patrolSpeed','patrolTurn'])document.getElementById(id).addEventListener('input',()=>{document.getElementById('patrolCalibrated').checked=false;});
const patrolLabels={idle:'جاهزة',stopped:'متوقفة',running:'الدورة قيد التنفيذ',turn_test:'اختبار يمين',turn_test_done:'انتهى اختبار اليمين',lap_complete:'اكتملت الدورة وتوقفت عند QR1',camera_or_qr_stale:'توقفت بسبب انقطاع صور قارئ QR',expected_qr_timeout:'توقفت لأن الرمز المتوقع لم يظهر ضمن المهلة',unexpected_qr:'توقفت بسبب قراءة رمز خارج الترتيب'};
async function refreshPatrol(){
  if(!window.RG?.connected||RG.updating){setTimeout(refreshPatrol,1000);return;}
  try {const data=await RG.request('/api/status');const m=data.motion;
    document.getElementById('patrolStatus').textContent=(patrolLabels[m.patrol_reason]||m.patrol_reason||'')+(m.patrol_expected?' — الرمز التالي QR'+m.patrol_expected:'');
    statusValue.textContent=patrolLabels[m.patrol_reason]||'Stopped';
  }catch(e){document.getElementById('patrolStatus').textContent='تعذر قراءة حالة السيارة. الدورة لها مهلة توقف داخل المتحكم.';}
  finally {setTimeout(refreshPatrol,1000);}
}
let patrolPolling=false;
window.addEventListener('robot-status',()=>{if(!patrolPolling){patrolPolling=true;refreshPatrol();}});
stopButton.addEventListener("click",()=>{RG.stop();statusValue.textContent="Stop requested";});
speedSlider.addEventListener("input",()=>{speedValue.textContent=speedSlider.value+"%";});
speedValue.textContent=speedSlider.value+"%";
const carStatus = document.getElementById("carStatus");

document.querySelectorAll("[data-car-command]").forEach(b=>b.addEventListener("pointerdown",()=>{carStatus.textContent="Command requested; physical motion not measured";}));
const viewImageButton = document.getElementById("viewImageButton");
const imageModal = document.getElementById("imageModal");
const closeImageButton = document.getElementById("closeImageButton");

viewImageButton.addEventListener("click", function () {
  imageModal.classList.add("open");
});

closeImageButton.addEventListener("click", function () {
  imageModal.classList.remove("open");
});

const testAlertButton = document.getElementById("testAlertButton");
testAlertButton.hidden=true;
const alertsValue = document.getElementById("alertsValue");
const alertLocationValue = document.getElementById("alertLocationValue");
const alertTimeValue = document.getElementById("alertTimeValue");
const modalDetails = document.querySelector(".modal-box p");
const alertObjectValue = document.getElementById("alertObjectValue");
const modalObjectValue = document.getElementById("modalObjectValue");
const imageUpload = document.getElementById("imageUpload");
const alertPreview = document.getElementById("alertPreview");
const modalPreview = document.getElementById("modalPreview");
const alertPerson = document.querySelector(".captured-image .person");
const modalPerson = document.querySelector(".modal-image .person");
const alertStorageKey = "robotGuardLatestAlert";
const logStorageKey = "robotGuardLogEntries";
const alertImageStorageKey = "robotGuardAlertImage";
let selectedAlertImage = localStorage.getItem(alertImageStorageKey) || "";
let alertCount = Number(alertsValue.textContent);

function getAlertTime() {
  return new Date().toLocaleString("en-GB", {
    day: "2-digit",
    month: "short",
    year: "numeric",
    hour: "2-digit",
    minute: "2-digit"
  });
}

function showAlertImage(imageSource) {
  if (!imageSource) return;

  alertPreview.src = imageSource;
  modalPreview.src = imageSource;
  alertPreview.classList.add("show");
  modalPreview.classList.add("show");
  alertPerson.style.display = "none";
  modalPerson.style.display = "none";
}

async function saveAlertToArchive(alert, imageSource, uploadedImage) {
  const archivedAlert = {
    createdAt: Date.now(),
    location: alert.location,
    time: alert.time,
    object: alert.object,
    imageUnavailable: false
  };

  try {
    if (uploadedImage instanceof Blob) {
      archivedAlert.image = uploadedImage;
    } else {
      const response = await fetch(imageSource, { cache: "no-store" });

      if (!response.ok) {
        throw new Error("Snapshot unavailable");
      }

      archivedAlert.image = await response.blob();
    }
  } catch (error) {
    archivedAlert.imageUnavailable = true;
  }

  try {
    await robotGuardArchive.saveAlert(archivedAlert);
  } catch (error) {
    console.error("Could not save alert to the archive", error);
  }
}

async function restoreLatestArchivedImage() {
  try {
    const alerts = await robotGuardArchive.getAllAlerts();
    const latestAlert = alerts[0];

    if (latestAlert && latestAlert.image) {
      showAlertImage(URL.createObjectURL(latestAlert.image));
    }
  } catch (error) {
    console.error("Could not restore the latest alert image", error);
  }
}

function createPersonAlert(confidence, imageSource, uploadedImage) {
  const alertLocation = "Near " + locationValue.textContent;
  const alertTime = getAlertTime();
  const detectedObject =
    "PERSON · " + Math.round(Number(confidence) * 100) + "%";

  clearInterval(timer);
  timer = null;
  statusValue.textContent = "Alert detected";

  alertCount = alertCount + 1;
  alertsValue.textContent = alertCount;
  alertLocationValue.textContent = alertLocation;
  alertTimeValue.textContent = alertTime;
  alertObjectValue.textContent = detectedObject;
  modalObjectValue.textContent = detectedObject;
  modalDetails.textContent = alertLocation + " · " + alertTime;

  saveLatestAlert();

  const latestCameraPhoto = cameraUrl + "?t=" + Date.now();
  const alertImageSource = imageSource || selectedAlertImage || latestCameraPhoto;

  showAlertImage(alertImageSource);
  saveAlertToArchive({
    location: alertLocation,
    time: alertTime,
    object: detectedObject
  }, alertImageSource, uploadedImage);

  addLog("Alert", alertLocation, detectedObject + " detected");
  imageModal.classList.add("open");
}

testAlertButton.addEventListener("click", function () {
  createPersonAlert(0.92);
});

const logBody = document.getElementById("logBody");

function getLogTime() {
  return new Date().toLocaleTimeString("en-GB", {
    hour: "2-digit",
    minute: "2-digit",
    second: "2-digit"
  });
}

function addLog(type, location, details) {
  const entry = {
    time: getLogTime(),
    type: type,
    location: location,
    details: details
  };

  renderLogEntry(entry, "prepend");

  const savedEntries = JSON.parse(localStorage.getItem(logStorageKey) || "[]");
  savedEntries.unshift(entry);
  localStorage.setItem(logStorageKey, JSON.stringify(savedEntries.slice(0, 30)));
}

function renderLogEntry(entry, position) {
  if (!logBody) return;

  const emptyLogRow = document.getElementById("emptyLogRow");
  if (emptyLogRow) emptyLogRow.remove();
  const row = document.createElement("tr");

  [entry.time, entry.type, entry.location, entry.details].forEach(function (value) {
    const cell = document.createElement("td");
    cell.textContent = value;
    row.appendChild(cell);
  });

  if (position === "prepend") {
    logBody.prepend(row);
  } else {
    logBody.appendChild(row);
  }
}

function saveLatestAlert() {
  localStorage.setItem(alertStorageKey, JSON.stringify({
    count: alertCount,
    location: alertLocationValue.textContent,
    time: alertTimeValue.textContent,
    object: alertObjectValue.textContent
  }));
}

function restoreSavedDashboardData() {
  const savedAlert = JSON.parse(localStorage.getItem(alertStorageKey) || "null");

  if (savedAlert) {
    alertCount = savedAlert.count;
    alertsValue.textContent = savedAlert.count;
    alertLocationValue.textContent = savedAlert.location;
    alertTimeValue.textContent = savedAlert.time;
    alertObjectValue.textContent = savedAlert.object;
    modalObjectValue.textContent = savedAlert.object;
    modalDetails.textContent = savedAlert.location + " · " + savedAlert.time;
  }

  showAlertImage(selectedAlertImage);

  if (logBody) {
    const savedEntries = JSON.parse(localStorage.getItem(logStorageKey) || "[]");
    savedEntries.forEach(function (entry) {
      renderLogEntry(entry, "append");
    });
  }
}

imageUpload.addEventListener("change", function (event) {
  const selectedImage = event.target.files[0];

  if (!selectedImage) return;

  const reader = new FileReader();

  reader.addEventListener("load", function () {
    selectedAlertImage = reader.result;
    localStorage.setItem(alertImageStorageKey, selectedAlertImage);
    showAlertImage(selectedAlertImage);
    createPersonAlert(0.92, selectedAlertImage, selectedImage);
    imageModal.classList.remove("open");
  });

  reader.readAsDataURL(selectedImage);
});

const liveMapButton = document.getElementById("liveMapButton");
const liveMap = document.getElementById("liveMap");

liveMapButton.addEventListener("click", function () {
  liveMap.scrollIntoView({
    behavior: "smooth",
    block: "start"
  });
});


const robotsButton = document.getElementById("robotsButton");
const robots = document.getElementById("robots");

robotsButton.addEventListener("click", function () {
  robots.scrollIntoView({
    behavior: "smooth",
    block: "start"
  });
});

const settingsButton = document.getElementById("settingsButton");
const settings = document.getElementById("settings");

settingsButton.addEventListener("click", function () {
  settings.scrollIntoView({
    behavior: "smooth",
    block: "start"
  });
});

const sidebarButtons = document.querySelectorAll(".sidebar button");

sidebarButtons.forEach(function (button) {
  button.addEventListener("click", function () {
    sidebarButtons.forEach(function (item) {
      item.classList.remove("active");
    });

    button.classList.add("active");
  });
});

const dashboardButton = document.getElementById("dashboardButton");

dashboardButton.addEventListener("click", function () {
  window.scrollTo({
    top: 0,
    behavior: "smooth"
  });
}); 

const resumeButton = document.getElementById("resumeButton");

resumeButton.disabled=true;
const ROBOT_BASE_URL=location.origin;
const robotBaseUrlInput=document.getElementById("robotBaseUrl");
robotBaseUrlInput.value=ROBOT_BASE_URL;robotBaseUrlInput.readOnly=true;
document.getElementById("saveRobotUrlButton").disabled=true;
const cameraUrl=ROBOT_BASE_URL+"/snapshot.jpg";
const liveCameraPreview = document.getElementById("liveCameraPreview");
const cameraStatus = document.getElementById("cameraStatus");
const espStatus = document.getElementById("espStatus");
const detectionOverlay = document.getElementById("detectionOverlay");
const detectionContext = detectionOverlay.getContext("2d");
const aiStatus = document.getElementById("aiStatus");

function clearDetectionOverlay() {
  detectionContext.clearRect(0, 0, detectionOverlay.width, detectionOverlay.height);
}

function drawDetectionBoxes(objects, sourceWidth, sourceHeight) {
  const displayWidth = liveCameraPreview.clientWidth;
  const displayHeight = liveCameraPreview.clientHeight;

  if (!displayWidth || !displayHeight || !sourceWidth || !sourceHeight) {
    return;
  }

  detectionOverlay.width = Math.round(displayWidth);
  detectionOverlay.height = Math.round(displayHeight);
  clearDetectionOverlay();

  const scaleX = detectionOverlay.width / sourceWidth;
  const scaleY = detectionOverlay.height / sourceHeight;

  objects.forEach(function (object) {
    const isPerson = String(object.label).toLowerCase() === "person";
    const x = Number(object.x1) * scaleX;
    const y = Number(object.y1) * scaleY;
    const width = (Number(object.x2) - Number(object.x1)) * scaleX;
    const height = (Number(object.y2) - Number(object.y1)) * scaleY;
    const confidence = Math.round(Number(object.confidence) * 100);
    const label = String(object.label).toUpperCase() + " " + confidence + "%";

    detectionContext.strokeStyle = isPerson ? "#d83c4b" : "#2c9a6a";
    detectionContext.fillStyle = isPerson ? "#d83c4b" : "#2c9a6a";
    detectionContext.lineWidth = 3;
    detectionContext.strokeRect(x, y, width, height);

    detectionContext.font = "bold 14px Arial";
    const labelWidth = detectionContext.measureText(label).width + 16;
    detectionContext.fillRect(x, Math.max(0, y - 26), labelWidth, 24);
    detectionContext.fillStyle = "#ffffff";
    detectionContext.fillText(label, x + 8, Math.max(17, y - 9));
  });
}

function setAiStatus(text, color) {
  aiStatus.textContent = text;
  aiStatus.style.color = color;
}

async function refreshAiStatus() {
  if(window.RG?.updating)return;
  try {
    const response = await fetch(
      ROBOT_BASE_URL + "/ai-status?t=" + Date.now(),
      { cache: "no-store" }
    );

    if (!response.ok) {
      throw new Error("AI status unavailable");
    }

    const data = await response.json();

    if (data.ready === false) {
      setAiStatus("Starting...", "#b5862e");
    } else {
      setAiStatus("Ready", "#27845b");
    }
  } catch (error) {
    setAiStatus("Offline", "#b83a48");
  }
}
function refreshCameraFrame() {
  if(window.RG?.updating)return;
  liveCameraPreview.src = cameraUrl + "?t=" + Date.now();
}

liveCameraPreview.addEventListener("load", function () {
  cameraStatus.textContent = "Connected";
  cameraStatus.style.color = "#27845b";
  espStatus.textContent = "Connected";
espStatus.style.color = "#27845b";
});

liveCameraPreview.addEventListener("error", function () {
  cameraStatus.textContent = "Offline";
  cameraStatus.style.color = "#b83a48";
  espStatus.textContent = "Offline";
espStatus.style.color = "#b83a48";
});

refreshCameraFrame();
setInterval(refreshCameraFrame, 900);
refreshAiStatus();
setInterval(refreshAiStatus, 500);
let lastQrSequence = null;
let lastQrLocation = null;
locationValue.textContent="Unknown";robot.querySelector("span").textContent="No QR read yet";robot.style.visibility="hidden";

function getLocationFromQrText(text) {
  const match = String(text || "").match(/^QR[1-4]$/);
  return match ? match[0] : null;
}

async function refreshQrResult() {
  if(window.RG?.updating)return;
  try {
    const response = await fetch(
      ROBOT_BASE_URL + "/qr?t=" + Date.now(),
      { cache: "no-store" }
    );

    if (!response.ok) {
      throw new Error("QR unavailable");
    }

    const data = await response.json();

    if (!data.found) {
      return;
    }

    const detectedLocation = getLocationFromQrText(data.text);

    if (!detectedLocation) {
      return;
    }

    const isNewQr =
      data.seq !== lastQrSequence ||
      detectedLocation !== lastQrLocation;

    if (!isNewQr) {
      return;
    }

    lastQrSequence = data.seq;
    lastQrLocation = detectedLocation;

    if (locationValue.textContent !== detectedLocation) {
      moveRobot(detectedLocation);
    }
  } catch (error) {
    // The next update will retry automatically.
  }
}

refreshQrResult();
setInterval(refreshQrResult, 500);
let lastDetectionSequence = null;
let lastPersonAlertTime = 0;
const personAlertCooldown = 15000;

async function refreshDetections() {
  if(window.RG?.updating)return;
  try {
    const response = await fetch(
      ROBOT_BASE_URL + "/detections?t=" + Date.now(),
      { cache: "no-store" }
    );

    if (!response.ok) {
      throw new Error("Detections unavailable");
    }

    const data = await response.json();

    if (!data.ready || !Array.isArray(data.objects)) {
      clearDetectionOverlay();
      return;
    }

    drawDetectionBoxes(data.objects, data.width, data.height);

    if (data.seq === lastDetectionSequence) {
      return;
    }

    lastDetectionSequence = data.seq;

    const person = data.objects.find(function (object) {
      return String(object.label).toLowerCase() === "person";
    });

    if (!person) {
      return;
    }

    const now = Date.now();

    if (now - lastPersonAlertTime < personAlertCooldown) {
      return;
    }

    lastPersonAlertTime = now;

    createPersonAlert(
      person.confidence,
      cameraUrl + "?t=" + now
    );
  } catch (error) {
    // The next update retries automatically.
  }
}

refreshDetections();
setInterval(refreshDetections, 500);

restoreSavedDashboardData();
restoreLatestArchivedImage();
