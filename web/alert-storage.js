const robotGuardArchive = (function () {
  const databaseName = "robotGuardArchive";
  const storeName = "alerts";
  const databaseVersion = 1;

  function openDatabase() {
    return new Promise(function (resolve, reject) {
      const request = indexedDB.open(databaseName, databaseVersion);

      request.addEventListener("upgradeneeded", function () {
        const database = request.result;

        if (!database.objectStoreNames.contains(storeName)) {
          const store = database.createObjectStore(storeName, {
            keyPath: "id",
            autoIncrement: true
          });
          store.createIndex("createdAt", "createdAt");
        }
      });

      request.addEventListener("success", function () {
        resolve(request.result);
      });

      request.addEventListener("error", function () {
        reject(request.error);
      });
    });
  }

  async function saveAlert(alert) {
    const database = await openDatabase();

    return new Promise(function (resolve, reject) {
      const transaction = database.transaction(storeName, "readwrite");
      const store = transaction.objectStore(storeName);
      store.clear();
      const request = store.add(alert);

      let savedId;
      request.addEventListener("success", function () { savedId = request.result; });
      transaction.addEventListener("complete", function () {
        database.close();
        resolve(savedId);
      });
      transaction.addEventListener("abort", function () {
        database.close();
        reject(transaction.error || request.error || new Error("Image save aborted"));
      });
    });
  }

  async function getAllAlerts() {
    const database = await openDatabase();

    return new Promise(function (resolve, reject) {
      const transaction = database.transaction(storeName, "readonly");
      const request = transaction.objectStore(storeName).getAll();

      request.addEventListener("success", function () {
        resolve(request.result.sort(function (first, second) {
          return second.createdAt - first.createdAt;
        }));
      });

      request.addEventListener("error", function () {
        reject(request.error);
      });
    });
  }

  return {
    saveAlert: saveAlert,
    getAllAlerts: getAllAlerts
  };
})();
