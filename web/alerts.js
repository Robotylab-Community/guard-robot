(function () {
const archiveGrid = document.getElementById("archiveGrid");
const archiveEmpty = document.getElementById("archiveEmpty");
const archiveCount = document.getElementById("archiveCount");
const archiveImageModal = document.getElementById("archiveImageModal");
const closeArchiveImageButton = document.getElementById("closeArchiveImageButton");
const archiveModalTitle = document.getElementById("archiveModalTitle");
const archiveModalPreview = document.getElementById("archiveModalPreview");
const archiveModalFallback = document.getElementById("archiveModalFallback");
const archiveModalDetails = document.getElementById("archiveModalDetails");

function setArchiveImage(imageElement, fallbackElement, imageBlob, objectText) {
  if (!imageBlob) {
    imageElement.removeAttribute("src");
    imageElement.classList.remove("show");
    fallbackElement.textContent = "Image unavailable";
    fallbackElement.style.display = "block";
    return;
  }

  imageElement.src = URL.createObjectURL(imageBlob);
  imageElement.classList.add("show");
  fallbackElement.style.display = "none";
}

function openArchiveAlert(alert) {
  archiveModalTitle.textContent = alert.object;
  archiveModalDetails.textContent = alert.location + " · " + alert.time;
  setArchiveImage(
    archiveModalPreview,
    archiveModalFallback,
    alert.image,
    alert.object
  );
  archiveImageModal.classList.add("open");
}

function renderArchiveAlert(alert) {
  const card = document.createElement("article");
  card.className = "archive-alert";
  card.tabIndex = 0;

  const imageArea = document.createElement("div");
  imageArea.className = "archive-image";

  const image = document.createElement("img");
  image.alt = alert.object + " at " + alert.location;

  const fallback = document.createElement("span");
  fallback.className = "archive-image-fallback";

  setArchiveImage(image, fallback, alert.image, alert.object);
  imageArea.append(image, fallback);

  const details = document.createElement("div");
  details.className = "archive-details";

  const object = document.createElement("strong");
  object.textContent = alert.object;

  const location = document.createElement("span");
  location.textContent = alert.location;

  const time = document.createElement("span");
  time.textContent = alert.time;

  details.append(object, location, time);
  card.append(imageArea, details);

  card.addEventListener("click", function () {
    openArchiveAlert(alert);
  });

  card.addEventListener("keydown", function (event) {
    if (event.key === "Enter" || event.key === " ") {
      event.preventDefault();
      openArchiveAlert(alert);
    }
  });

  archiveGrid.appendChild(card);
}

async function loadArchive() {
  try {
    const alerts = await robotGuardArchive.getAllAlerts();
    archiveCount.textContent = alerts.length + (alerts.length === 1 ? " alert" : " alerts");
    archiveEmpty.hidden = alerts.length > 0;

    alerts.forEach(renderArchiveAlert);
  } catch (error) {
    archiveEmpty.hidden = false;
    archiveEmpty.textContent = "The alerts archive could not be loaded.";
  }
}

closeArchiveImageButton.addEventListener("click", function () {
  archiveImageModal.classList.remove("open");
});

archiveImageModal.addEventListener("click", function (event) {
  if (event.target === archiveImageModal) {
    archiveImageModal.classList.remove("open");
  }
});

loadArchive();
}());
