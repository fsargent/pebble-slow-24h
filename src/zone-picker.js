function zonePicker(catalog, dial) {
  var get = function(id) { return document.getElementById(id); };
  var list = get('zoneList'), search = get('zoneSearch'), query = get('query');
  var localOffset = -new Date().getTimezoneOffset();
  var selected = handValue.match(/.{10}/g).map(function(row) {
    var style = +row.slice(3,6);
    return {id: +row.slice(0,3), color: style & 63, thick: !!(style & 64), label: row.slice(6).replace(/-/g, '')};
  });

  function save() {
    handValue = selected.map(function(item) {
      var style = item.color | (item.thick ? 64 : 0);
      return ('00' + item.id).slice(-3) + ('00' + style).slice(-3) + (item.label + '----').slice(0,4);
    }).join('');
    dial.hands(selected.map(function(item) {
      var city = catalog[item.id];
      return {color:item.color, thick:item.thick, rule:item.id ? previewRules[city[5]] : null,
              label:item.label || (item.id ? city[0].toUpperCase().slice(0,7) : '')};
    }));
  }

  function add(parent, tag, text) {
    var node = document.createElement(tag);
    node.textContent = text || '';
    parent.appendChild(node);
    return node;
  }

  function duration(minutes) {
    if (!minutes) return 'Same time';
    var n = Math.abs(minutes);
    return (minutes < 0 ? '−' : '+') + (n >= 60 ? Math.floor(n / 60) + 'h' : '') +
      (n % 60 ? ' ' + n % 60 + 'm' : '');
  }

  function heading(parent, city) {
    var name = add(parent, 'span', city[0]);
    var zone = /^[+-]/.test(city[3]) ? 'UTC' + city[3] : city[3];
    add(name, 'small', city[1] + ' · ' + zone);
    add(parent, 'strong', duration(city[2] - localOffset));
  }

  function render() {
    dial.close();
    list.textContent = '';
    selected.forEach(function(item, index) {
      var city = catalog[item.id], name = index ? city[0] : 'Local time';
      var row = add(list, 'div');
      row.className = 'details';
      var title = add(row, 'div');
      if (index) heading(title, city);
      else add(title, 'b', name);
      var controls = add(row, 'div');
      var widths = add(controls, 'div');
      widths.className = 'segments';
      ['Thin','Thick'].forEach(function(text, i) {
        var label = add(widths, 'label');
        var input = add(label, 'input');
        input.type = 'radio';
        input.name = 'width' + index;
        input.checked = item.thick === !!i;
        input.setAttribute('aria-label', name + ' ' + text);
        input.onchange = function() { item.thick = !!i; save(); };
        add(label, 'span', text);
      });
      var color = add(controls, 'button', 'Colour');
      color.className = 'colour';
      color.setAttribute('aria-label', name + ' colour');
      function paint(value) {
        item.color = value;
        row.style.borderLeftColor = color.style.backgroundColor = dial.paint(value);
        color.style.color = dial.ink(value);
      }
      paint(item.color);
      color.onclick = function() {
        dial.open(color, item.color, function(value) { paint(value); save(); });
      };
      var bottom = add(row, 'div');
      var label = add(bottom, 'input');
      label.type = 'text';
      label.setAttribute('aria-label', name + ' dial label');
      label.placeholder = index ? 'Auto label' : 'Optional label';
      label.maxLength = 4;
      label.value = item.label;
      label.oninput = function() {
        item.label = label.value = label.value.toUpperCase().replace(/[^A-Z]/g, '').slice(0,4);
        save();
      };
      if (index) add(bottom, 'button', 'Remove').onclick = function() {
        selected.splice(index, 1);
        render();
        if (!search.hidden) filter();
      };
    });
    add(list, 'small', 'Labels use up to four letters. Leave blank for the city name or an unlabelled local hand.');
    get('addZone').hidden = selected.length >= 6 || !search.hidden;
    save();
  }

  function normalize(value) {
    return value.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f.']/g, '').replace(/−/g, '-').trim();
  }

  function filter() {
    var results = get('results'), term = normalize(query.value);
    var offset = /^(?:utc|gmt)?\s*([+-])([0-9]{1,2})(?::?([0-5][0-9]))?$/.exec(term);
    results.textContent = '';
    catalog.forEach(function(city, id) {
      if (!id || selected.some(function(item) { return item.id === id; })) return;
      var aliases = city[1] === 'United Kingdom' ? 'UK' : city[1] === 'United States' ? 'USA' :
        city[0] === 'UTC' ? 'GMT' : '';
      if (offset) {
        if (city[2] !== (offset[1] === '-' ? -1 : 1) * (+offset[2] * 60 + (+offset[3] || 0))) return;
      } else {
        var location = normalize(city[0] + ' ' + city[1] + ' ' + aliases);
        if (location.indexOf(term) < 0 && city[4].split('/').indexOf(term.toUpperCase()) < 0) return;
      }
      var button = add(results, 'button');
      heading(button, city);
      button.onclick = function() {
        var used = selected.map(function(item) { return item.color; });
        var color = [7,52,9,39,54,14].filter(function(n) { return used.indexOf(n) < 0; })[0];
        selected.push({id: id, color: color, thick: false, label: ''});
        search.hidden = true;
        render();
      };
    });
    if (!results.children.length) add(results, 'small', 'No matches. Try a country or UTC offset.');
    results.scrollTop = 0;
  }

  get('addZone').onclick = function() {
    this.hidden = true;
    search.hidden = false;
    query.value = '';
    filter();
    query.focus();
  };
  get('cancelZone').onclick = function() {
    search.hidden = true;
    get('addZone').hidden = false;
  };
  query.oninput = filter;
  render();
}
