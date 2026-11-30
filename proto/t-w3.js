(function () {
  const I = nem.__inv;
  I("later", "script", "B5:syntax\x1f\n\nvar a = ;");
  I("later", "script", "B5:runtime\x1f\n\nthrow new Error('x');");
  I("later", "quit", "");
})();