const logStorageKey = "robotGuardLogEntries";
const logBody = document.getElementById("logBody");
const emptyLogRow = document.getElementById("emptyLogRow");

function renderLogEntry(entry) {
  const row = document.createElement("tr");

  [entry.time, entry.type, entry.location, entry.details].forEach(function (value) {
    const cell = document.createElement("td");
    cell.textContent = value;
    row.appendChild(cell);
  });

  logBody.appendChild(row);
}

const savedEntries = JSON.parse(localStorage.getItem(logStorageKey) || "[]");

if (savedEntries.length) {
  emptyLogRow.remove();
  savedEntries.forEach(renderLogEntry);
}
