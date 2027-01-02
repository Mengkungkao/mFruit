/* mDeveloper desktop navigation, project chooser and board setup. */
"use strict";
(() => {
  const paths = {
    projects: "M3 7h18v14H3z M3 7V4h7l3 3",
    board: "M5 5h14v14H5z M9 9h6v6H9z M9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3",
    history: "M4 12a8 8 0 1 0 2-5L3 10m0-5v5h5m4-2v5l3 2",
    tools: "M7 3v7m0 4v7M17 3v3m0 4v11M4 10h6v4H4zm10-4h6v4h-6z",
    serial: "M2 12h4l3-8 5 16 3-8h5",
    ai: "m11 4 2.5 6 6 2.5-6 2.5-2.5 6-2.5-6-6-2.5 6-2.5zM19 2v5m-2.5-2.5h5",
    settings: "M10 3h4l.7 2.5 2 .9L19 5l2 3.5-2 2v3l2 2-2 3.5-2.3-1.4-2 .9L14 21h-4l-.7-2.5-2-.9L5 19l-2-3.5 2-2v-3l-2-2L5 5l2.3 1.4 2-.9z M15 12a3 3 0 1 1-6 0 3 3 0 1 1 6 0",
    plus: "M5 12h14m-7-7v14",
    git: "M7 8v8m0-8a3 3 0 1 1 0-6 3 3 0 1 1 0 6m0 8a3 3 0 1 1 0 6 3 3 0 1 1 0-6m10-6a3 3 0 1 1 0-6 3 3 0 1 1 0 6m0 0q0 5-5 5H9",
    zip: "M4 4h16v4H4z M6 8v12h12V8m-8 4h4",
    right: "m9 6 6 6-6 6",
    close: "M6 6l12 12M18 6 6 18",
    build: "M6 4v16l14-8z",
    upload: "M12 16V3m-6 6 6-6 6 6M4 15v5h16v-5",
    libraries: "M4 4h4v16H4zM11 4v16M15 5l5 14",
    bottom: "M3 4h18v16H3z M3 14h18",
    folder: "M3 7h18v13H3z M3 7V4h7l3 3 M12 11v5m-2.5-2.5h5",
    search: "M11 4a7 7 0 1 0 0 14 7 7 0 1 0 0-14 M16 16l5 5",
    refresh: "M20 10a8 8 0 1 0-2 8m2-14v6h-6",
  };
  function icon(key) {
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    svg.setAttribute("viewBox", "0 0 24 24");
    svg.setAttribute("aria-hidden", "true");
    const path = document.createElementNS(svg.namespaceURI, "path");
    path.setAttribute("d", paths[key]);
    svg.append(path);
    svg.classList.add("mf-icon");
    return svg;
  }
  function button(label, action, glyph, style = "") {
    return h("button", {type: "button", class: style, onclick: action, title: label},
      glyph && icon(glyph), h("span", {}, label));
  }
  // The explorer's tools, drawn like every other icon here.
  const drawn = {"New file": "plus", "New folder": "folder", "Refresh": "refresh", "Search in project": "search"};
  const originalTools = sideTools;
  sideTools = function(buttons) {
    originalTools(buttons);
    for (const b of $$("#side-tools button")) {
      if (!drawn[b.title]) continue;
      b.replaceChildren(icon(drawn[b.title]));
      b.setAttribute("aria-label", b.title);
    }
  };
  function toggleAI() {
    if (S.settings["ui.layout"] === "ai-bottom") {
      const active = !document.body.classList.contains("no-bottom") && $("#bottom-tabs [data-panel=ai].active");
      if (active) return closeOutput();
      document.body.classList.remove("no-ai");
      showPanel("ai");
    } else {
      document.body.classList.toggle("no-ai");
      cm.refresh();
    }
  }
  function toggleSerial() {
    if (!document.body.classList.contains("no-bottom") && $("#bottom-tabs [data-panel=serial]").classList.contains("active")) {
      closeOutput();
    } else {
      showPanel("serial");
    }
  }
  // The toolbar, the tab, and Monitor beside a board all open it with this.
  const originalPanel = showPanel;
  // A small screen shows one page at a time, so it has to turn to the panel's.
  // Claude's own builds leave the page alone: the bar above the tabs shows them.
  const pageOf = {output: "build", serial: "serial", terminal: "terminal"};
  showPanel = function(name) {
    originalPanel(name);
    const byClaude = name === "output" && (M.view === "ai" || S.jobs.get(S.outputJob)?.meta?.source === "ai");
    if (isPhone() && pageOf[name] && M.view !== pageOf[name] && !byClaude) return mShow(pageOf[name]);
    if (name === "serial") offerUsbSerial();
  };
  // The board may have been plugged in since.
  $("#serial-connect").addEventListener("click", () => offerUsbSerial());
  // Otherwise the monitor of a board on its own USB port stays empty, and
  // nothing says why.
  const offered = new Set();
  async function offerUsbSerial() {
    const p = S.project;
    if (!p || offered.has(p.id)) return;
    try { if (!(await GET(`project/${p.id}/usb-serial`)).off) return; } catch (e) { return; }
    offered.add(p.id);
    confirmDialog("Show this board's messages over USB?",
      "This project sends its serial messages to the board's pins, so they don't arrive over USB. " +
      "Turn on “USB serial on boot” and build it again? You are asked once more before it goes to the board.",
      "Turn On and Build", async () => {
        try {
          await POST(`project/${p.id}/board`, {id: "usb_cdc_on_boot", value: "1"});
          await loadProject(p.id);
          await buildThenUpload();
        } catch (e) { fail(e); }
      });
  }
  function closeOutput() {
    document.body.classList.add("no-bottom");
    if (S.settings["ui.layout"] === "ai-bottom") document.body.classList.add("no-ai");
    cm.refresh();
  }
  function openSettings() {
    // Display modes for the LCD and automatic browser launch do not apply here.
    const all = S.fields;
    const hidden = new Set(["ui.display_mode", "ui.desktop_ide", "ui.open_browser"]);
    S.fields = all.filter(field => !hidden.has(field.key));
    try { settingsDialog(); } finally { S.fields = all; }
  }

  // A project opens straight into its source, including a folder, ZIP or recent project.
  const changeView = setView;
  setView = function(view) {
    if (!isPhone() && view === "dashboard") {
      section = "Projects";
      if (S.state) refreshState();
    }
    changeView(view);
    if (isPhone() || view !== "explorer" || !S.project || S.active) return;
    const files = S.tree.filter(e => !e.dir && !e.path.startsWith("test/"));
    const main = files.find(e => /(^|\/)(main\.(cpp|c)|[^/]+\.ino)$/i.test(e.path))
      || files.find(e => /\.(cpp|c|h|py|md|txt)$/i.test(e.path));
    if (main) openFile(main.path);
    else showEditor();
  };

  // The project chooser stays separate from the working editor. Dashboard
  // updates are driven by mDeveloper's own project, device and tool events.
  let section = "Projects";
  const dashboard = renderDashboard;
  renderDashboard = function() {
    if (isPhone()) return dashboard();
    if (S.view !== "dashboard" || !S.state) return;
    const root = $("#dashboard");
    const page = h("main", {class: "mf-page"});
    const header = h("header", {}, h("h1", {}, section), h("div", {class: "spacer"}));
    const body = h("div", {class: "mf-content"});
    page.append(header, body);
    const nav = h("nav", {class: "mf-nav", "aria-label": "Studio"},
      h("div", {class: "mf-brand"}, h("img", {src: "/static/icon.svg", alt: ""}), "mDeveloper"));
    const choose = (name, glyph) => {
      const item = button(name, () => {
        section = name;
        renderDashboard();
        if (name === "Activity") refreshState();
      }, glyph);
      if (name === section) item.setAttribute("aria-current", "page");
      nav.append(item);
    };
    choose("Projects", "projects");
    choose("Boards", "board");
    choose("Activity", "history");
    nav.append(h("div", {class: "mf-label"}, "Tools"),
      button("Serial Monitor", toggleSerial, "serial"), button("AI Engineer", toggleAI, "ai"));
    choose("Toolchains", "tools");
    nav.append(h("div", {class: "spacer"}));
    if (S.project) nav.append(button("Resume editing", () => setView("explorer"), "right"));
    nav.append(button("Settings", openSettings, "settings"));
    if (section === "Projects") projects(header, body);
    if (section === "Boards") {
      header.append(button("Refresh", () => POST("devices/refresh").catch(fail), "refresh", "btn"));
      const panel = h("div", {class: "mf-list"});
      renderHardware(panel);
      body.append(panel);
    }
    if (section === "Toolchains") tools(header, body);
    if (section === "Activity") activity(body);
    const scroll = $("h1", root)?.textContent === section ? $(".mf-page", root).scrollTop : 0;
    const focus = root.contains(document.activeElement) && document.activeElement.title;
    root.replaceChildren(nav, page);
    page.scrollTop = scroll;
    if (focus) $$("button", root).find(b => b.title === focus)?.focus({preventScroll: true});
    markTabs();
  };

  function projects(header, body) {
    header.append(button("Open Folder…", () => openFolderDialog(), "projects", "btn"),
      button("New Project", () => newProjectWizard(), "plus", "btn primary"));
    const boards = h("div", {class: "mf-boards"});
    for (const [key, name] of [["esp32", "ESP32"], ["arduino", "Arduino"], ["pico", "Pico"], ["stm32", "STM32"]]) {
      const item = button(name, () => newProjectWizard(key), null, "mf-board " + key);
      item.title = "New " + name + " project";
      const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
      const use = document.createElementNS(svg.namespaceURI, "use");
      use.setAttribute("href", "/static/boards.svg#" + key);
      svg.setAttribute("viewBox", "0 0 160 104");
      svg.setAttribute("aria-hidden", "true");
      svg.append(use);
      item.prepend(h("div", {}, svg));
      item.append(icon("plus"));
      boards.append(item);
    }
    body.append(h("h2", {}, "Start with a board"), boards);
    const recent = h("div", {class: "mf-list"});
    const entries = [S.project, ...S.state.recent].filter(Boolean);
    const seen = new Set();
    for (const project of entries) {
      if (seen.has(project.id)) continue;
      seen.add(project.id);
      recent.append(projectRow(project));
    }
    const heading = h("h2", {}, "Recent Projects", h("div", {class: "spacer"}),
      button("All Projects", allProjects, null, "mf-link"));
    if (!entries.length) recent.append(h("div", {class: "mf-empty"}, icon("projects"),
      h("strong", {}, "No recent projects"), h("span", {}, "Projects you create or open will appear here.")));
    body.append(heading, recent, h("div", {class: "mf-import"},
      button("Import ZIP", zipImport, "zip"), button("Clone from Git", cloneDialog, "git")));
  }

  function projectRow(project) {
    const item = button(project.name, () => { closeModal(); openProject(project.id); }, "projects", "mf-row");
    item.append(h("small", {}, project.board_name), icon("right"));
    return item;
  }
  async function allProjects() {
    let projects;
    try { projects = (await GET("projects")).projects; } catch (e) { fail(e); return; }
    const filter = h("input", {type: "search", placeholder: "Search by name, board or build tool",
      "aria-label": "Search projects"});
    const results = h("div", {class: "mf-list"});
    function update() {
      const query = filter.value.trim().toLowerCase();
      const rows = projects.filter(p => [p.name, p.board_name, p.toolchain_name].join(" ").toLowerCase().includes(query));
      results.replaceChildren(...rows.map(projectRow));
      if (!rows.length) results.append(h("p", {class: "mf-row muted"}, query ? "No matching projects" : "No projects yet"));
    }
    filter.oninput = update;
    filter.onkeydown = e => { if (e.key === "Enter") $("button", results)?.click(); };
    update();
    openModal(h("div", {class: "mf-search"}, h("h2", {}, "All Projects"), filter, results,
      h("div", {class: "buttons"}, button("Close", closeModal, null, "btn"))));
  }

  function tools(header, body) {
    header.append(button("Refresh", async () => {
      try { await POST("tools/refresh"); await refreshState(); } catch (e) { fail(e); }
    }, "refresh", "btn"));
    const list = h("div", {class: "mf-list"});
    for (const tool of S.state.tools.filter(t => t.installable || ["make", "git", "cc"].includes(t.id))) {
      const row = h("div", {class: "mf-row"}, h("span", {class: tool.found ? "dot ok" : "dot"}),
        h("span", {}, tool.name), h("small", {}, tool.found ? tool.version || "Installed" : "Not installed"));
      if (!tool.found && tool.installable) row.append(button("Install", () => installTool(tool.id), null, "btn"));
      else if (tool.id === "claude" && tool.found) row.append(button("Account", claudeDialog, null, "btn"));
      list.append(row);
    }
    body.append(list);
  }
  function activity(body) {
    for (const [label, records] of [["Recent builds", S.state.recent_builds], ["Recent uploads", S.state.recent_uploads]]) {
      const list = h("div", {class: "mf-list"});
      body.append(h("h2", {}, label), list);
      for (const rec of records) list.append(h("div", {class: "mf-row"},
        h("span", {class: rec.state === "succeeded" ? "dot ok" : "dot err"}),
        h("span", {}, rec.project), h("small", {}, rec.action + " · " + rec.state), h("small", {}, fmtTime(rec.time))));
      if (!records.length) list.append(h("div", {class: "mf-row muted"}, "No activity yet"));
    }
    const m = S.state.machine;
    if (m) body.append(h("p", {class: "muted"}, [m.model || m.arch, m.memory_mb && m.memory_mb + " MB RAM",
      S.state.web.lan ? "Network sharing on" : "This device only"].filter(Boolean).join(" · ")));
  }

  // Start with a board and a suggested name. Keep the less common build
  // and USB options available without making them prerequisites for editing.
  newProjectWizard = async function(platform) {
    let defaults, usbSerial;
    try {
      if (!S.boards) await loadBoards();
      ({defaults, usb_serial: usbSerial} = await GET("boards/defaults"));
    } catch (e) { fail(e); return; }
    const {platforms, boards} = S.boards;
    const connected = Object.keys(defaults).find(k => defaults[k].reason === "connected");
    const initial = platforms[platform] ? platform : connected || S.project?.platform || "esp32";
    const option = (value, text) => h("option", {value}, text);
    const family = h("select", {}, Object.entries(platforms).map(([key, value]) => option(key, value)));
    family.value = initial;
    const model = h("select");
    const name = h("input", {type: "text", autocomplete: "off"});
    const tool = h("select");
    const rate = h("select", {}, [9600, 57600, 115200, 230400, 460800, 921600].map(n => option(n, n)));
    rate.value = "115200";
    // Until somebody chooses, it is for the board that is there when the
    // project is created: it may be plugged in while this is open.
    let usbChosen = false;
    const usb = h("input", {type: "checkbox", onchange: () => { usbChosen = true; }});
    const usbLabel = h("label", {}, usb, "USB serial on boot");
    const hint = h("p", {class: "muted"});
    const row = (title, control) => h("label", {}, h("span", {}, title), control);
    const baud = row("Serial baud", rate);
    const advanced = h("details", {}, h("summary", {}, "Build and serial options"),
      row("Build with", tool), baud, usbLabel);
    const submit = h("button", {type: "submit", class: "btn primary"}, "Create Project");
    const form = h("form", {class: "mf-wizard"}, h("h2", {}, "New Project"),
      row("Name", name), row("Platform", family), row("Board", model), hint, advanced,
      h("p", {class: "muted"}, "Save in " + (S.settings["dev.projects_dir"] || "~/mdeveloper-projects")),
      h("div", {class: "buttons"}, button("Cancel", closeModal, null, "btn"), submit));
    let board;
    function changeTool() {
      const selected = board.options[tool.value];
      const installed = S.state.tools.some(t => t.id === selected.toolchain && t.found);
      const extra = installed ? "" : " You can install the build tools when you’re ready.";
      hint.textContent = (family.value === "generic" ? "Start with a C/C++ program." :
        "The starter program prints a message over serial.") + extra;
      usbLabel.hidden = !(board.native_usb && family.value === "esp32" && selected.framework === "arduino");
      baud.hidden = family.value === "generic";
    }
    function changeBoard() {
      board = boards.find(b => b.id === model.value);
      const d = defaults[family.value];
      name.placeholder = d.board_id === board.id ? d.name : board.name + " project";
      tool.replaceChildren(...board.options.map((o, i) => option(i, o.label)));
      const preferred = board.options.findIndex(o => o.toolchain === d.toolchain && o.framework === d.framework);
      if (preferred >= 0) tool.selectedIndex = preferred;
      if (!usbChosen) usb.checked = usbSerial;
      changeTool();
    }
    function changeFamily() {
      model.replaceChildren(...boards.filter(b => b.platform === family.value).map(b => option(b.id, b.name)));
      model.value = defaults[family.value].board_id;
      changeBoard();
    }
    family.onchange = changeFamily;
    model.onchange = changeBoard;
    tool.onchange = changeTool;
    changeFamily();
    form.onsubmit = async event => {
      event.preventDefault();
      if (submit.disabled) return;
      submit.disabled = true;
      const selected = board.options[tool.value];
      try {
        const res = await POST("projects/create", {name: name.value.trim(), board_id: board.id,
          toolchain: selected.toolchain, framework: selected.framework,
          baud: Number(rate.value),
          ...(usbChosen && !usbLabel.hidden ? {usb_cdc_on_boot: usb.checked} : {})});
        closeModal();
        await loadProject(res.project.id);
        setView("explorer");
        if (res.requirements.length) {
          const missing = res.requirements[0];
          toast(missing.label + " is needed to build. Choose Build to set it up.", "", 6500);
        }
      } catch (e) { fail(e); submit.disabled = false; }
    };
    openModal(form);
  };

  // Preserve the editor's own build and upload handlers, including all
  // preflight checks and confirmation. Add direct access to optional panes.
  const navIcons = {dashboard: "projects", explorer: "projects", hardware: "board", libraries: "libraries",
    git: "git", ai: "ai", bottom: "bottom"};
  for (const b of $$("#activity button")) {
    b.replaceChildren(icon(navIcons[b.dataset.view || b.dataset.toggle]));
    b.setAttribute("aria-label", b.title);
    if (b.dataset.view) b.addEventListener("click", () => {
      if (innerWidth <= 960 && !$("#ai").classList.contains("in-bottom")) {
        document.body.classList.add("no-ai");
        cm.refresh();
      }
    });
  }
  const brand = $(".topbar .brand");
  brand.replaceChildren(button("Projects", () => setView("dashboard"), "projects"));
  $("#btn-build").replaceChildren(icon("build"), h("span", {}, "Build"));
  $("#btn-build").classList.add("primary");
  $("#btn-upload").replaceChildren(icon("upload"), h("span", {}, "Upload"));
  $("#btn-upload").classList.remove("primary");
  $("#btn-upload").title = "Upload firmware after checking the board";
  $("#btn-settings").replaceChildren(icon("settings"));
  $("#btn-settings").addEventListener("click", event => {
    event.stopImmediatePropagation();
    openSettings();
  }, true);
  const serial = button("Serial Monitor", toggleSerial, "serial", "mf-action mf-serial");
  const ai = button("AI Engineer", toggleAI, "ai", "mf-action mf-ai");
  $("#claude-pill").before(serial, ai);
  $(".ai-head .spacer").after($("#claude-pill"));
  $(".ai-head").append(button("Close AI Engineer", toggleAI, "close", "mf-close"));
  $("#bottom-tabs").append(button("Close panel", closeOutput, "close", "mf-close"));
  $("#activity [data-toggle=ai]").addEventListener("click", event => {
    event.stopImmediatePropagation();
    toggleAI();
  }, true);
  document.body.classList.add("no-ai", "no-bottom");
  $("#bottom-tabs").addEventListener("click", event => {
    if (event.target.closest("[data-panel=ai]")) document.body.classList.remove("no-ai");
  });

  // Keep dialogs navigable without a mouse, including those opened by mDeveloper.
  const dialog = $("#modal");
  dialog.setAttribute("role", "dialog");
  dialog.setAttribute("aria-modal", "true");
  dialog.addEventListener("keydown", event => {
    if (event.key !== "Tab") return;
    const items = $$("button:not(:disabled),input:not(:disabled),select:not(:disabled),textarea,summary", dialog)
      .filter(el => el.getClientRects().length);
    const first = items[0], last = items.at(-1);
    if (first && document.activeElement === (event.shiftKey ? first : last)) {
      event.preventDefault();
      (event.shiftKey ? last : first).focus();
    }
  });
  const desktop = () => {
    if (isPhone()) return;
    if (!S.active && S.view !== "dashboard") setView("dashboard");
    else renderDashboard();
  };
  PHONE.addEventListener("change", desktop);
  desktop();
})();
