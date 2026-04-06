function doGet(e) {
  try {
    var ss     = SpreadsheetApp.getActiveSpreadsheet();
    var attend = ss.getSheetByName("Sheet1");
    var fmap   = ss.getSheetByName("Sheet2");

    var action = e.parameter.action;

    if (action == "enroll")     return enrollStudent(fmap, e);
    if (action == "attendance") return markAttendance(attend, fmap, e);
    if (action == "bypass")     return bypassAttendance(attend, e);
    if (action == "count")      return countWeek(attend, e);

    return ContentService
      .createTextOutput("INVALID_ACTION")
      .setMimeType(ContentService.MimeType.TEXT);

  } catch (err) {
    return ContentService
      .createTextOutput("SCRIPT_ERR:" + err.toString())
      .setMimeType(ContentService.MimeType.TEXT);
  }
}

// ─────────────── ENROLL ───────────────
function enrollStudent(fmap, e) {
  try {
    var fingerId = e.parameter.fingerId;
    var reg      = e.parameter.reg;

    if (!fingerId || !reg) {
      return ContentService
        .createTextOutput("MISSING_DATA")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    fingerId = String(fingerId).trim();
    reg      = String(reg).trim();

    var lastRow = fmap.getLastRow();

    if (lastRow > 1) {
      var fpCol  = fmap.getRange(2, 1, lastRow - 1, 1).getValues();
      var regCol = fmap.getRange(2, 2, lastRow - 1, 1).getValues();

      for (var i = 0; i < fpCol.length; i++) {
        if (String(fpCol[i][0]).trim() == fingerId) {
          return ContentService
            .createTextOutput("FP_EXISTS")
            .setMimeType(ContentService.MimeType.TEXT);
        }
        if (String(regCol[i][0]).trim() == reg) {
          return ContentService
            .createTextOutput("REG_EXISTS")
            .setMimeType(ContentService.MimeType.TEXT);
        }
      }
    }

    fmap.appendRow([fingerId, reg]);

    return ContentService
      .createTextOutput("ENROLLED")
      .setMimeType(ContentService.MimeType.TEXT);

  } catch (err) {
    return ContentService
      .createTextOutput("SCRIPT_ERR:" + err.toString())
      .setMimeType(ContentService.MimeType.TEXT);
  }
}

// ─────────────── MARK ATTENDANCE ───────────────
function markAttendance(attend, fmap, e) {
  try {
    var fingerId = e.parameter.fingerId;
    var week     = e.parameter.week;

    if (!fingerId || !week) {
      return ContentService
        .createTextOutput("MISSING_DATA")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    fingerId = String(fingerId).trim();
    week     = week.toUpperCase().trim();

    // Validate week range WEEK1–WEEK12
    var weekNum = parseInt(week.replace("WEEK", ""), 10);
    if (isNaN(weekNum) || weekNum < 1 || weekNum > 12) {
      return ContentService
        .createTextOutput("INVALID_WEEK")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    // Lookup reg no from fingerprint map
    var reg      = null;
    var fLastRow = fmap.getLastRow();

    if (fLastRow > 1) {
      var fpCol = fmap.getRange(2, 1, fLastRow - 1, 1).getValues();
      var frCol = fmap.getRange(2, 2, fLastRow - 1, 1).getValues();

      for (var i = 0; i < fpCol.length; i++) {
        if (String(fpCol[i][0]).trim() == fingerId) {
          reg = String(frCol[i][0]).trim();
          break;
        }
      }
    }

    if (!reg) {
      return ContentService
        .createTextOutput("FP_NOT_MAPPED")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    // Find week column
    var headers = attend.getRange(1, 1, 1, attend.getLastColumn()).getValues()[0];
    var weekCol = -1;

    for (var h = 0; h < headers.length; h++) {
      if (String(headers[h]).toUpperCase().trim() == week) {
        weekCol = h;
        break;
      }
    }

    if (weekCol == -1) {
      return ContentService
        .createTextOutput("INVALID_WEEK")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    // Read only reg column and week column
    var lastRow  = attend.getLastRow();
    var regCol   = attend.getRange(2, 2, lastRow - 1, 1).getValues();
    var weekData = attend.getRange(2, weekCol + 1, lastRow - 1, 1).getValues();

    for (var i = 0; i < regCol.length; i++) {
      if (String(regCol[i][0]).trim() == reg) {
        var current = String(weekData[i][0]).trim().toUpperCase();

        if (current == "PRESENT") {
          return ContentService
            .createTextOutput("DUPLICATE")
            .setMimeType(ContentService.MimeType.TEXT);
        }

        attend.getRange(i + 2, weekCol + 1).setValue("PRESENT");

        return ContentService
          .createTextOutput("OK")
          .setMimeType(ContentService.MimeType.TEXT);
      }
    }

    return ContentService
      .createTextOutput("NOT_FOUND")
      .setMimeType(ContentService.MimeType.TEXT);

  } catch (err) {
    return ContentService
      .createTextOutput("SCRIPT_ERR:" + err.toString())
      .setMimeType(ContentService.MimeType.TEXT);
  }
}

// ─────────────── BYPASS ATTENDANCE ───────────────
function bypassAttendance(attend, e) {
  try {
    var reg  = e.parameter.reg;
    var week = e.parameter.week;

    if (!reg || !week) {
      return ContentService
        .createTextOutput("MISSING_DATA")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    week = week.toUpperCase().trim();
    reg  = String(reg).trim();

    // Validate week range WEEK1–WEEK12
    var weekNum = parseInt(week.replace("WEEK", ""), 10);
    if (isNaN(weekNum) || weekNum < 1 || weekNum > 12) {
      return ContentService
        .createTextOutput("INVALID_WEEK")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    // Find week column
    var headers = attend.getRange(1, 1, 1, attend.getLastColumn()).getValues()[0];
    var weekCol = -1;

    for (var h = 0; h < headers.length; h++) {
      if (String(headers[h]).toUpperCase().trim() == week) {
        weekCol = h;
        break;
      }
    }

    if (weekCol == -1) {
      return ContentService
        .createTextOutput("INVALID_WEEK")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    // Read only reg column and week column
    var lastRow  = attend.getLastRow();
    var regCol   = attend.getRange(2, 2, lastRow - 1, 1).getValues();
    var weekData = attend.getRange(2, weekCol + 1, lastRow - 1, 1).getValues();

    for (var i = 0; i < regCol.length; i++) {
      if (String(regCol[i][0]).trim() == reg) {
        var current = String(weekData[i][0]).trim().toUpperCase();

        if (current == "PRESENT") {
          return ContentService
            .createTextOutput("DUPLICATE")
            .setMimeType(ContentService.MimeType.TEXT);
        }

        attend.getRange(i + 2, weekCol + 1).setValue("PRESENT");

        return ContentService
          .createTextOutput("OK")
          .setMimeType(ContentService.MimeType.TEXT);
      }
    }

    return ContentService
      .createTextOutput("NOT_FOUND")
      .setMimeType(ContentService.MimeType.TEXT);

  } catch (err) {
    return ContentService
      .createTextOutput("SCRIPT_ERR:" + err.toString())
      .setMimeType(ContentService.MimeType.TEXT);
  }
}

// ─────────────── COUNT ATTENDANCE ───────────────
function countWeek(attend, e) {
  try {
    var week = e.parameter.week;

    if (!week) {
      return ContentService
        .createTextOutput("0")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    week = week.toUpperCase().trim();

    // Validate week range WEEK1–WEEK12
    var weekNum = parseInt(week.replace("WEEK", ""), 10);
    if (isNaN(weekNum) || weekNum < 1 || weekNum > 12) {
      return ContentService
        .createTextOutput("0")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    var headers = attend.getRange(1, 1, 1, attend.getLastColumn()).getValues()[0];
    var weekCol = -1;

    for (var h = 0; h < headers.length; h++) {
      if (String(headers[h]).toUpperCase().trim() == week) {
        weekCol = h;
        break;
      }
    }

    if (weekCol == -1) {
      return ContentService
        .createTextOutput("0")
        .setMimeType(ContentService.MimeType.TEXT);
    }

    var lastRow  = attend.getLastRow();
    var weekData = attend.getRange(2, weekCol + 1, lastRow - 1, 1).getValues();
    var count    = 0;

    for (var i = 0; i < weekData.length; i++) {
      if (String(weekData[i][0]).trim().toUpperCase() == "PRESENT") count++;
    }

    return ContentService
      .createTextOutput(String(count))
      .setMimeType(ContentService.MimeType.TEXT);

  } catch (err) {
    return ContentService
      .createTextOutput("0")
      .setMimeType(ContentService.MimeType.TEXT);
  }
}

// ─────────────── KEEP WARM ───────────────
function keepWarm() {
  try {
    var ss    = SpreadsheetApp.getActiveSpreadsheet();
    var sheet = ss.getSheetByName("Sheet1");
    if (sheet) {
      sheet.getRange(1, 1).getValue(); // lightweight real read
    }
    Logger.log("warm OK");
  } catch (e) {
    Logger.log("warm error: " + e.toString());
  }
}