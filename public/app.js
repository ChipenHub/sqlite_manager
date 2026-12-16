"use strict";

const $ = (selector) => document.querySelector(selector);
const loginForm = $("#login");
const editor = $("#editor");
const roles = { owner: "Owner", editor: "Editor", viewer: "Viewer" };
const modules = {
    classes: {
        title: "Classes", columns: [["name", "Class name"]],
        fields: [["name", "Class name", "text", 100]],
    },
    students: {
        title: "Students", columns: [["student_no", "Student number"], ["name", "Name"], ["class_name", "Class"]],
        fields: [["student_no", "Student number", "text", 64], ["name", "Name", "text", 100], ["class_id", "Class", "classes"]],
    },
    courses: {
        title: "Courses", columns: [["code", "Course code"], ["name", "Course name"]],
        fields: [["code", "Course code", "text", 64], ["name", "Course name", "text", 100]],
    },
    grades: {
        title: "Grades", columns: [["student_no", "Student number"], ["student_name", "Student"],
            ["course_code", "Course code"], ["course_name", "Course"], ["score", "Score"]],
        fields: [["student_id", "Student", "students"], ["course_id", "Course", "courses"], ["score", "Score (0–100)", "number"]],
    },
    admins: {
        title: "Administrators", columns: [["username", "Username"], ["role", "Role"]],
        fields: [["username", "Username", "text", 64], ["role", "Role", "roles"], ["password", "Password", "password", 128]],
    },
};
let user, active, rows, lookups, editing, busy = false;
const gradeFilters = { student: "", course: "" };

function node(tag, text) {
    const element = document.createElement(tag);
    if (text !== undefined) element.textContent = text;
    return element;
}

function button(text, action) {
    const element = node("button", text);
    element.type = "button";
    element.addEventListener("click", action);
    return element;
}

async function api(path, method = "GET", data = {}) {
    const options = method === "GET" ? {} : {
        method, headers: { "Content-Type": "application/json" }, body: JSON.stringify(data),
    };
    const response = await fetch(`/api/${path}`, options);
    const result = await response.json().catch(() => ({}));
    if (!response.ok) {
        const error = new Error(result.error || `Request failed (${response.status})`);
        error.status = response.status;
        throw error;
    }
    return result;
}

function showLogin() {
    user = undefined;
    loginForm.reset();
    loginForm.hidden = false;
    $("#workspace").hidden = true;
}

async function run(action) {
    if (busy) return;
    busy = true;
    $("#message").textContent = "";
    try {
        await action();
    } catch (error) {
        if (error.status === 401 && user) showLogin();
        $("#message").textContent = error.message;
    } finally {
        busy = false;
    }
}

function renderNav() {
    $("#identity").textContent = `Signed in as ${user.username} (${roles[user.role]})`;
    $("#modules").replaceChildren(...Object.entries(modules)
        .filter(([key]) => key !== "admins" || user.role === "owner")
        .map(([key, module]) => {
            const control = button(module.title, () => run(() => load(key)));
            if (key === active) control.setAttribute("aria-current", "page");
            return control;
        }));
}

async function load(key) {
    const sources = modules[key].fields.map((field) => field[2]).filter((source) => source in modules);
    const [records, ...data] = await Promise.all([api(key), ...sources.map((source) => api(source))]);
    active = key;
    rows = records;
    lookups = Object.fromEntries(sources.map((source, i) => [source, data[i]]));
    $("#section").textContent = modules[key].title;
    renderNav();
    renderEditor();
    renderFilters();
    renderTable();
}

function renderEditor(row) {
    editing = row;
    editor.replaceChildren();
    editor.hidden = user.role === "viewer";
    if (editor.hidden) return;
    const self = active === "admins" && row?.id === user.id;
    let missing = false;
    for (const [key, label, type, limit] of modules[active].fields) {
        let input;
        if (type === "roles" || type in lookups) {
            input = node("select");
            input.add(new Option("Select…", ""));
            if (type === "roles") {
                for (const [value, title] of Object.entries(roles)) input.add(new Option(title, value));
                input.disabled = self;
            } else {
                for (const item of lookups[type]) {
                    const title = type === "students" ? `${item.student_no} — ${item.name}`
                        : type === "courses" ? `${item.code} — ${item.name}` : item.name;
                    input.add(new Option(title, item.id));
                }
                if (!lookups[type].length) missing = true;
            }
        } else {
            input = node("input");
            input.type = type;
            if (limit) input.maxLength = limit;
            if (type === "number") {
                input.min = "0";
                input.max = "100";
                input.step = "any";
            } else if (type === "password") {
                input.minLength = 12;
                input.autocomplete = "new-password";
            }
        }
        input.name = key;
        input.required = type !== "password" || !row;
        input.value = type === "password" ? "" : row?.[key] ?? "";
        const field = node("label", type === "password" && row ? "New password (optional)" : label);
        field.append(input);
        editor.append(field);
    }
    const save = node("button", row ? "Save changes" : "Add record");
    save.type = "submit";
    save.disabled = missing;
    editor.append(save);
    if (row) editor.append(button("Cancel", () => renderEditor()));
    if (missing) editor.append(node("span", "Add the required records in the other modules first."));
}

function renderFilters() {
    const filters = $("#filters");
    filters.replaceChildren();
    filters.hidden = active !== "grades";
    if (filters.hidden) return;
    for (const [key, title] of [["student", "Find by student number or name"], ["course", "Find by course code or name"]]) {
        const label = node("label", title);
        const input = node("input");
        input.type = "search";
        input.value = gradeFilters[key];
        input.addEventListener("input", () => {
            gradeFilters[key] = input.value;
            renderTable();
        });
        label.append(input);
        filters.append(label);
    }
}

function matches(filter, ...values) {
    const term = filter.trim().toLocaleLowerCase();
    return values.some((value) => value.toLocaleLowerCase().includes(term));
}

function renderTable() {
    const table = $("#records");
    const columns = modules[active].columns;
    const writable = user.role !== "viewer";
    table.replaceChildren();
    const headings = table.createTHead().insertRow();
    for (const title of [...columns.map(([, label]) => label), ...(writable ? ["Actions"] : [])]) {
        const cell = node("th", title);
        cell.scope = "col";
        headings.append(cell);
    }
    const body = table.createTBody();
    const visible = active === "grades" ? rows.filter((row) =>
        matches(gradeFilters.student, row.student_no, row.student_name) &&
        matches(gradeFilters.course, row.course_code, row.course_name)) : rows;
    for (const row of visible) {
        const entry = body.insertRow();
        for (const [key] of columns) entry.insertCell().textContent = key === "role" ? roles[row.role] : row[key];
        if (!writable) continue;
        const actions = entry.insertCell();
        actions.append(button("Edit", () => {
            if (busy) return;
            renderEditor(row);
            editor.querySelector("input, select").focus();
        }));
        if (active !== "admins" || row.id !== user.id) {
            actions.append(button("Delete", () => run(async () => {
                if (!window.confirm("Delete this record?")) return;
                await api(`${active}/${row.id}`, "DELETE");
                await load(active);
            })));
        }
    }
    if (!visible.length) {
        const cell = body.insertRow().insertCell();
        cell.colSpan = columns.length + Number(writable);
        cell.textContent = "No records found.";
    }
}

async function enterWorkspace() {
    user = await api("me");
    loginForm.reset();
    loginForm.hidden = true;
    $("#workspace").hidden = false;
    gradeFilters.student = gradeFilters.course = "";
    await load("students");
}

loginForm.addEventListener("submit", (event) => {
    event.preventDefault();
    run(async () => {
        await api("login", "POST", Object.fromEntries(new FormData(loginForm)));
        await enterWorkspace();
    });
});

$("#logout").addEventListener("click", () => run(async () => {
    await api("logout", "POST");
    showLogin();
}));

editor.addEventListener("submit", (event) => {
    event.preventDefault();
    run(async () => {
        const data = {};
        for (const [key, , type] of modules[active].fields) {
            const value = editor.elements.namedItem(key).value;
            if (type === "password" && editing && !value) continue;
            data[key] = type === "number" || type in lookups ? Number(value) : type === "password" ? value : value.trim();
        }
        await api(editing ? `${active}/${editing.id}` : active, editing ? "PUT" : "POST", data);
        if (active === "admins" && editing?.id === user.id) {
            if (data.password) {
                showLogin();
                $("#message").textContent = "Password changed. Sign in again.";
                return;
            }
            user = await api("me");
        }
        await load(active);
    });
});

run(async () => {
    try {
        await enterWorkspace();
    } catch (error) {
        showLogin();
        if (error.status !== 401) throw error;
    }
});
