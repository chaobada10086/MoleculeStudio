// Stateless formatting helpers shared by MoleculeStudio Database Web UI.
// Loaded via /database_web_format.js; also works as a CommonJS module for tests.
(function (root) {
  'use strict';

  function escapeHtmlText(text) {
    if (text === null || text === undefined) return '';
    return String(text).replace(/[&<>"']/g, function (c) {
      return '&#' + c.charCodeAt(0) + ';';
    });
  }

  // CAS formatting & official check-digit validation (mirrors RFID-Chemical-Inventory APK).
  function formatCasDigits(digits) {
    var d = String(digits === null || digits === undefined ? '' : digits)
      .replace(/\D/g, '')
      .slice(0, 10);
    if (d.length <= 3) return d;
    return d.slice(0, -3) + '-' + d.slice(-3, -1) + '-' + d.slice(-1);
  }

  function validateCasDigits(digits, translate) {
    var tr = typeof translate === 'function' ? translate : function (s) { return s; };
    var d = String(digits === null || digits === undefined ? '' : digits).replace(/\D/g, '');
    if (d.length < 5 || d.length > 10) {
      return { ok: false, msg: d.length ? tr('CAS 需 5~10 位数字') : '' };
    }
    var check = Number(d[d.length - 1]);
    var body = d.slice(0, -1);
    var sum = 0;
    for (var i = 0; i < body.length; i++) {
      sum += Number(body[body.length - 1 - i]) * (i + 1);
    }
    return sum % 10 === check
      ? { ok: true, msg: tr('✓ CAS 校验位通过') }
      : { ok: false, msg: tr('✗ 校验位不通过，请核对数字') };
  }

  var api = {
    escapeHtmlText: escapeHtmlText,
    formatCasDigits: formatCasDigits,
    validateCasDigits: validateCasDigits,
  };

  if (typeof module !== 'undefined' && module.exports) {
    module.exports = api;
  }
  if (root) {
    root.MSDbFormat = api;
  }
})(typeof globalThis !== 'undefined' ? globalThis : (typeof window !== 'undefined' ? window : this));
