let currentSessionId = null;
let currentUsername = null;
let chart = null;
let serverUrl = window.location.origin || 'http://localhost:8080';
const defaultColors = [
    '#3498db', '#e74c3c', '#2ecc71', '#f39c12', '#9b59b6',
    '#1abc9c', '#d35400', '#c0392b', '#16a085', '#8e44ad'
];
document.addEventListener('DOMContentLoaded', function() {
    console.log('DOM загружен, инициализация...');
    const savedSessionId = localStorage.getItem('sessionId');
    const savedUsername = localStorage.getItem('username');
    if (savedSessionId && savedUsername) {
        showStartStatus('⏳ Восстановление сессии...', 'info');
        setTimeout(() => {
            autoLogin(savedSessionId, savedUsername);
        }, 500);
    } else {
        checkServerStatus();
    }
    document.getElementById('startUsername').focus();
    document.getElementById('startUsername').addEventListener('keypress', function(e) {
        if (e.key === 'Enter') {
            document.getElementById('startPassword').focus();
        }
    });
    document.getElementById('startPassword').addEventListener('keypress', function(e) {
        if (e.key === 'Enter') {
            startLogin();
        }
    });
});
async function checkServerStatus() {
    try {
        const response = await fetch(serverUrl);
        if (response.ok) {
            showStartStatus('✅ Подключение успешно', 'success');
            return true;
        } else {
            showStartStatus('❌ Ошибка подключения к серверу', 'error');
            return false;
        }
    } catch (error) {
        showStartStatus('⚠️ Не удалось подключиться к серверу', 'warning');
        return false;
    }
}
async function autoLogin(sessionId, username) {
    try {
        currentSessionId = sessionId;
        currentUsername = username;
        const response = await fetch(`${serverUrl}/api/checkSession`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ sessionId: sessionId, username: username })
        }).catch(() => null);
        if (response && response.ok) {
            const data = await response.json();
            if (data.success) {
                showMainInterface(username, true);
                showStatus(`✅ Добро пожаловать, ${username}!`, 'success');
                return;
            }
        }
        localStorage.removeItem('sessionId');
        localStorage.removeItem('username');
        showStartStatus('❌ Сессия истекла. Войдите заново.', 'error');
    } catch (error) {
        console.error('Ошибка автоматического входа:', error);
        localStorage.removeItem('sessionId');
        localStorage.removeItem('username');
        showStartStatus('❌ Ошибка автоматического входа. Войдите заново.', 'error');
    }
}
async function startLogin() {
    const username = document.getElementById('startUsername').value.trim();
    const password = document.getElementById('startPassword').value;
    if (!username || !password) {
        showStartStatus('Введите имя пользователя и пароль', 'error');
        return;
    }
    try {
        showStartStatus('⏳ Вход в систему...', 'info');
        const response = await fetch(`${serverUrl}/api/login`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ username, password })
        });
        const data = await response.json();
        if (data.success) {
            currentSessionId = data.sessionId;
            currentUsername = data.username;
            localStorage.setItem('sessionId', currentSessionId);
            localStorage.setItem('username', currentUsername);
            showMainInterface(username, true);
            showStatus(`✅ Добро пожаловать, ${username}!`, 'success');
        } else {
            showStartStatus(`❌ Ошибка входа: ${data.error}`, 'error');
        }
    } catch (error) {
        showStartStatus(`❌ Ошибка сети: ${error.message}`, 'error');
    }
}
async function startRegister() {
    const username = document.getElementById('startUsername').value.trim();
    const password = document.getElementById('startPassword').value;
    if (!username || !password) {
        showStartStatus('Введите имя пользователя и пароль', 'error');
        return;
    }
    try {
        showStartStatus('⏳ Регистрация...', 'info');
        const response = await fetch(`${serverUrl}/api/register`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ username, password })
        });
        const data = await response.json();
        if (data.success) {
            showStartStatus('✅ Регистрация успешна! Входим в систему...', 'success');
            setTimeout(async () => {
                await startLogin();
            }, 1000);
        } else {
            showStartStatus(`❌ Ошибка: ${data.error}`, 'error');
        }
    } catch (error) {
        showStartStatus(`❌ Ошибка сети: ${error.message}`, 'error');
    }
}
function startAsGuest() {
    currentSessionId = null;
    currentUsername = 'Гость';
    showMainInterface('Гость', false);
    showStatus('✅ Работаем без регистрации', 'success');
}
function showMainInterface(username, isRegistered = false) {
    document.getElementById('startScreen').style.display = 'none';
    document.getElementById('mainInterface').classList.add('show');
    document.getElementById('usernameDisplay').textContent = username;
    if (isRegistered) {
        document.getElementById('historySection').style.display = 'block';
    }
    document.body.style.background = '#f5f5f5';
    initApp();
}
function initApp() {
    console.log('Инициализация приложения...');
    initChart();
    setupEventListeners();
    if (currentUsername === 'Гость') {
        showStatus('✅ Готов к работе в гостевом режиме', 'success');
    } else {
        showStatus('✅ Готов к работе', 'success');
    }
}
function setupEventListeners() {
    const funcInput = document.getElementById('functionInput');
    if (funcInput) {
        funcInput.addEventListener('keypress', function(e) {
            if (e.key === 'Enter') {
                calculateAndPlot();
            }
        });
    }
    let resizeTimeout;
    window.addEventListener('resize', function() {
        clearTimeout(resizeTimeout);
        resizeTimeout = setTimeout(function() {
            if (chart) {
                const container = document.querySelector('.chart-container');
                const canvas = document.getElementById('graphCanvas');
                canvas.width = container.clientWidth;
                canvas.height = container.clientHeight;
                chart.resize();
                chart.update('none');
            }
        }, 250);
    });
}
function setExample(expression) {
    document.getElementById('functionInput').value = expression;
}
function initChart() {
    console.log('Инициализация графика...');
    const ctx = document.getElementById('graphCanvas').getContext('2d');
    const container = document.querySelector('.chart-container');
    const canvas = document.getElementById('graphCanvas');
    if (!canvas) {
        console.error('Canvas не найден!');
        return;
    }
    canvas.width = container.clientWidth;
    canvas.height = container.clientHeight;
    console.log('Canvas размеры:', canvas.width, 'x', canvas.height);
    chart = new Chart(ctx, {
        type: 'scatter',
        data: {
            datasets: []
        },
        options: {
            responsive: false,
            maintainAspectRatio: false,
            scales: {
                x: {
                    type: 'linear',
                    position: 'center',
                    title: {
                        display: true,
                        text: 'X',
                        font: {
                            size: 14,
                            weight: 'bold'
                        }
                    },
                    grid: {
                        color: 'rgba(0,0,0,0.1)'
                    },
                    min: -5,
                    max: 5
                },
                y: {
                    type: 'linear',
                    position: 'center',
                    title: {
                        display: true,
                        text: 'Y = f(X)',
                        font: {
                            size: 14,
                            weight: 'bold'
                        }
                    },
                    grid: {
                        color: 'rgba(0,0,0,0.1)'
                    },
                    min: -5,
                    max: 5
                }
            },
            plugins: {
                legend: {
                    display: true,
                    position: 'top',
                    labels: {
                        font: {
                            size: 14
                        },
                        usePointStyle: true,
                        pointStyle: 'circle'
                    }
                },
                tooltip: {
                    mode: 'index',
                    intersect: false,
                    callbacks: {
                        label: function(context) {
                            return `${context.dataset.label}: (${context.parsed.x.toFixed(3)}, ${context.parsed.y.toFixed(3)})`;
                        }
                    }
                }
            },
            elements: {
                line: {
                    spanGaps: false
                },
                point: {
                    radius: 0,
                    hoverRadius: 3
                }
            },
            animation: {
                duration: 300
            },
            interaction: {
                intersect: false,
                mode: 'nearest'
            }
        }
    });
    console.log('График инициализирован');
}
function updateChart(points, expression, color) {
    if (!chart) {
        console.error('Chart не инициализирован');
        return;
    }
    console.log('Добавление графика:', expression, 'точек:', points.length);
    const chartData = points.map(p => ({
        x: p.x,
        y: p.y === null ? undefined : p.y
    }));
    const isDerivative = expression.includes("f'(x)");
    let label;
    if (isDerivative) {
        const select = document.getElementById('derivativeFunctionSelect');
        const selectedIndex = parseInt(select.value);
        let originalFunction = expression;
        if (!isNaN(selectedIndex) && chart.data.datasets[selectedIndex]) {
            const originalDataset = chart.data.datasets[selectedIndex];
            originalFunction = originalDataset.label.replace('y = ', '');
        }
        label = `y = f'(x) = (${originalFunction})'`;
    } else {
        label = `y = ${expression}`;
    }
    const newDataset = {
        label: label,
        data: chartData,
        borderColor: color,
        backgroundColor: color + '20',
        borderWidth: 2,
        pointRadius: 0,
        pointHoverRadius: 3,
        fill: false,
        tension: 0.2,
        showLine: true,
        spanGaps: false
    };
    chart.data.datasets.push(newDataset);
    updateChartScale();
    chart.update();
    updateGraphInfo();
    updateGraphsList();
    updateDerivativeFunctionList();
    return chart.data.datasets.length - 1;
}
function updateChartScale() {
    if (chart.data.datasets.length > 0) {
        let allXValues = [];
        let allYValues = [];
        chart.data.datasets.forEach(dataset => {
            dataset.data.forEach(point => {
                if (point.y !== undefined && point.y !== null) {
                    allXValues.push(point.x);
                    allYValues.push(point.y);
                }
            });
        });
        if (allXValues.length > 0 && allYValues.length > 0) {
            const xMin = Math.min(...allXValues);
            const xMax = Math.max(...allXValues);
            const yMin = Math.min(...allYValues);
            const yMax = Math.max(...allYValues);
            const xPadding = Math.max((xMax - xMin) * 0.05, 0.1);
            const yPadding = Math.max((yMax - yMin) * 0.05, 0.1);
            const maxAbsX = Math.max(Math.abs(xMin - xPadding), Math.abs(xMax + xPadding));
            const maxAbsY = Math.max(Math.abs(yMin - yPadding), Math.abs(yMax + yPadding));
            chart.options.scales.x.min = -maxAbsX;
            chart.options.scales.x.max = maxAbsX;
            chart.options.scales.y.min = -maxAbsY;
            chart.options.scales.y.max = maxAbsY;
        }
    }
}
function updateGraphInfo() {
    const info = document.getElementById('graphDetails');
    if (!chart || chart.data.datasets.length === 0) {
        info.innerHTML = '<span style="color: #666;">Графики не построены</span>';
        return;
    }
    let totalPoints = 0;
    let validPoints = 0;
    chart.data.datasets.forEach(dataset => {
        dataset.data.forEach(point => {
            totalPoints++;
            if (point.y !== undefined && point.y !== null) {
                validPoints++;
            }
        });
    });
    const xMin = chart.scales.x.min || chart.options.scales.x.min || 0;
    const xMax = chart.scales.x.max || chart.options.scales.x.max || 0;
    const yMin = chart.scales.y.min || chart.options.scales.y.min || 0;
    const yMax = chart.scales.y.max || chart.options.scales.y.max || 0;
    info.innerHTML = `
        <strong>Всего графиков:</strong> ${chart.data.datasets.length}<br>
        <strong>Диапазон X:</strong> от ${xMin.toFixed(2)} до ${xMax.toFixed(2)}<br>
        <strong>Диапазон Y:</strong> от ${yMin.toFixed(2)} до ${yMax.toFixed(2)}<br>
    `;
}
function updateGraphsList() {
    const graphsList = document.getElementById('graphsList');
    if (!chart || chart.data.datasets.length === 0) {
        graphsList.innerHTML = '<div style="text-align: center; color: #666; padding: 20px;">Нет построенных графиков</div>';
        return;
    }
    let html = '';
    chart.data.datasets.forEach((dataset, index) => {
        const color = dataset.borderColor;
        const validPoints = dataset.data.filter(p => p.y !== undefined && p.y !== null).length;
        const totalPoints = dataset.data.length;
        const label = dataset.label;
        html += `
            <div class="graph-list-item" style="border-left-color: ${color};">
                <span class="graph-color-indicator" style="background-color: ${color};"></span>
                <strong>${label}</strong><br>
                <small>Точек: ${validPoints}/${totalPoints}</small>
                <button onclick="removeGraph(${index})" class="remove-graph-btn">
                    ✕ Удалить
                </button>
            </div>
        `;
    });
    graphsList.innerHTML = html;
}
function updateDerivativeFunctionList() {
    const select = document.getElementById('derivativeFunctionSelect');
    const currentValue = select.value;
    select.innerHTML = '<option value="">Выберите функцию</option>';
    if (!chart || chart.data.datasets.length === 0) {
        return;
    }
    chart.data.datasets.forEach((dataset, index) => {
        if (!dataset.label.includes("f'(x)")) {
            const option = document.createElement('option');
            option.value = index;
            option.textContent = dataset.label;
            select.appendChild(option);
        }
    });
    if (currentValue !== "" && chart.data.datasets[currentValue]) {
        select.value = currentValue;
    }
}
function removeGraph(index) {
    if (chart && chart.data.datasets.length > index) {
        const dataset = chart.data.datasets[index];
        const isDerivative = dataset.label.includes("f'(x)");
        chart.data.datasets.splice(index, 1);
        chart.update();
        updateGraphInfo();
        updateGraphsList();
        updateDerivativeFunctionList();

        if (isDerivative) {
            const resultElement = document.getElementById('derivativeResult');
            resultElement.style.display = 'none';
        }

        showStatus('✅ График удален', 'success');
    }
}
function clearAllGraphs() {
    if (chart && chart.data.datasets.length > 0 && confirm('Удалить все графики?')) {
        chart.data.datasets = [];
        chart.update();
        updateGraphInfo();
        updateGraphsList();
        updateDerivativeFunctionList();
        showStatus('✅ Все графики удалены', 'success');
    } else if (!chart || chart.data.datasets.length === 0) {
        showStatus('Нет графиков для удаления', 'info');
    }
}
function showStatus(message, type = 'info') {
    const statusEl = document.getElementById('status');
    statusEl.textContent = message;
    statusEl.className = `status ${type}`;
}
function showStartStatus(message, type = 'info') {
    const statusEl = document.getElementById('startStatus');
    statusEl.textContent = message;
    statusEl.className = `status ${type}`;
}
async function calculateAndPlot() {
    const expression = document.getElementById('functionInput').value.trim();
    if (!expression) {
        showStatus('❌ Введите функцию для построения', 'error');
        return;
    }
    let from = parseFloat(document.getElementById('fromX').value);
    let to = parseFloat(document.getElementById('toX').value);
    let points = parseInt(document.getElementById('pointsCount').value);
    if (isNaN(from) || isNaN(to) || from >= to) {
        showStatus('❌ Неверный диапазон X', 'error');
        return;
    }
    if (isNaN(points) || points < 10 || points > 5000) {
        showStatus('❌ Количество точек должно быть от 10 до 5000', 'error');
        return;
    }
    const exprLower = expression.toLowerCase();
    const isTrigonometric = exprLower.includes('tan') || exprLower.includes('cot') || 
                          exprLower.includes('ctg') || exprLower.includes('tg');
    if (isTrigonometric) {
        if (to - from > 3 * Math.PI) {
            const center = (from + to) / 2;
            from = center - 1.5 * Math.PI;
            to = center + 1.5 * Math.PI;
            document.getElementById('fromX').value = from.toFixed(2);
            document.getElementById('toX').value = to.toFixed(2);
            showStatus('⚠️ Диапазон скорректирован для лучшего отображения', 'warning');
        }
        points = Math.min(points * 2, 2000);
        document.getElementById('pointsCount').value = points;
    }
    showStatus('⏳ Вычисление на сервере...', 'info');
    try {
        const response = await fetch(`${serverUrl}/api/calculate`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                expression: expression,
                from: from,
                to: to,
                points: points
            })
        });
        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }
        const data = await response.json();
        if (data.success) {
            const userColor = document.getElementById('lineColor').value;
            const color = userColor !== '#3498db' ? userColor : 
                defaultColors[chart.data.datasets.length % defaultColors.length];
            updateChart(data.points, expression, color);
            showStatus(`✅ График построен`, 'success');
            if (currentSessionId && currentUsername !== 'Гость') {
                saveGraphToServer(expression, data.points, from, to)
                    .then(() => {
                        showStatus(`✅ График построен и сохранен`, 'success');
                    })
                    .catch(error => {
                        console.log('График сохранён локально, но не на сервере:', error);
                    });
            }
            document.getElementById('functionInput').value = '';
        } else {
            showStatus(`❌ Ошибка: ${data.error}`, 'error');
        }
    } catch (error) {
        console.error('Ошибка при построении графика:', error);
        showStatus(`❌ Ошибка: ${error.message}`, 'error');
    }
}
async function saveGraphToServer(expression, points, fromX, toX) {
    try {
        const validPoints = points.filter(p => p.y !== null);
        const response = await fetch(`${serverUrl}/api/plot`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                sessionId: currentSessionId,
                function: expression,
                points: validPoints,
                fromX: fromX,
                toX: toX
            })
        });
        const data = await response.json();
        return data;
    } catch (error) {
        console.error('Ошибка сохранения графика:', error);
        throw error;
    }
}
async function loadHistory() {
    if (!currentSessionId) {
        showStatus('❌ Войдите, чтобы просмотреть историю', 'warning');
        return;
    }
    try {
        showStatus('⏳ Загрузка истории...', 'info');
        const response = await fetch(`${serverUrl}/api/history`, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify({ sessionId: currentSessionId })
        });
        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }
        const data = await response.json();
        if (data.success) {
            const historyList = document.getElementById('historyList');
            historyList.innerHTML = '';
            if (data.history && data.history.length > 0) {
                const sortedHistory = [...data.history].sort((a, b) => {
                    return new Date(b.date) - new Date(a.date);
                });
                sortedHistory.forEach((item, index) => {
                    const div = document.createElement('div');
                    div.className = 'history-item';
                    const points = item.points ? item.points.split(';').filter(p => p) : [];
                    const functionName = item.function || 'Неизвестная функция';
                    const shortFunction = functionName.length > 50 
                        ? functionName.substring(0, 47) + '...' 
                        : functionName;
                    const escapedPoints = (item.points || '').replace(/"/g, '&quot;');
                    const escapedFunction = (item.function || '').replace(/"/g, '&quot;');
                    div.innerHTML = `
                        <div style="display: flex; justify-content: space-between; align-items: flex-start;">
                            <div>
                                <strong>${shortFunction}</strong><br>
                                <small style="color: #666;">
                                    📅 ${item.date} | 
                                    📊 Точек: ${points.length} | 
                                    📏 X: [${item.fromX?.toFixed(2) || '?'}...${item.toX?.toFixed(2) || '?'}]
                                </small>
                            </div>
                        </div>
                        <div style="margin-top: 10px; display: flex; gap: 8px;">
                            <button onclick="loadGraphFromHistory('${escapedPoints}', '${escapedFunction}', ${item.fromX || -5}, ${item.toX || 5})" 
                                    style="padding: 6px 12px; font-size: 12px; background-color: #3498db; color: white; border: none; border-radius: 4px; cursor: pointer;">
                                📈 Загрузить
                            </button>
                            <button onclick="deleteHistoryItem(${item.id})" 
                                    style="padding: 6px 12px; font-size: 12px; background-color: #e74c3c; color: white; border: none; border-radius: 4px; cursor: pointer;">
                                🗑️ Удалить
                            </button>
                        </div>
                    `;
                    historyList.appendChild(div);
                });
                showStatus(`✅ Загружено ${data.history.length} графиков из истории`, 'success');
            } else {
                historyList.innerHTML = '<div style="text-align: center; color: #666; padding: 20px;">Нет сохраненных графиков</div>';
                showStatus('📭 История графиков пуста', 'info');
            }
        } else {
            showStatus(`❌ Ошибка: ${data.error}`, 'error');
        }
    } catch (error) {
        console.error('Ошибка загрузки истории:', error);
        showStatus(`❌ Ошибка сети: ${error.message}`, 'error');
    }
}
function loadGraphFromHistory(pointsStr, functionExpression, fromX = -5, toX = 5) {
    try {
        const points = [];
        if (pointsStr && pointsStr !== 'undefined') {
            const pairs = pointsStr.split(";").filter(p => p.trim() !== "");
            for (const pair of pairs) {
                const xy = pair.split(",");
                if (xy.length === 2) {
                    const x = parseFloat(xy[0]);
                    const y = parseFloat(xy[1]);
                    if (!isNaN(x) && !isNaN(y)) {
                        points.push({ x: x, y: y });
                    }
                }
            }
        }
        if (points.length > 0) {
            document.getElementById('fromX').value = fromX;
            document.getElementById('toX').value = toX;
            document.getElementById('functionInput').value = functionExpression || 'Из истории';
            const color = defaultColors[chart.data.datasets.length % defaultColors.length];
            updateChart(points, functionExpression || 'из истории', color);
            showStatus(`✅ Загружен график ${functionExpression || 'из истории'}`, 'success');
        } else {
            showStatus('❌ Нет данных для загрузка', 'error');
        }
    } catch (error) {
        showStatus(`❌ Ошибка загрузки: ${error.message}`, 'error');
    }
}
async function deleteHistoryItem(graphId) {
    if (!confirm(`Удалить график #${graphId} из истории?`)) {
        return;
    }
    if (!currentSessionId) {
        showStatus('❌ Войдите, чтобы управлять историей', 'warning');
        return;
    }
    try {
        const response = await fetch(`${serverUrl}/api/delete`, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify({ 
                sessionId: currentSessionId,
                graphId: graphId })
        });
        const data = await response.json();
    if (data.success) {
        showStatus('✅ График удален из истории', 'success');
        loadHistory();
    } else {
        showStatus(`❌ Ошибка удаления: ${data.error}`, 'error');
    }
    } catch (error) {
        showStatus(`❌ Ошибка сети: ${error.message}`, 'error');
    }
}
async function clearHistory() {
    if (!currentSessionId) {
        showStatus('❌ Войдите, чтобы управлять историей', 'warning');
        return;
    }
    if (!confirm('Удалить ВСЮ историю графиков? Это действие нельзя отменить.')) {
        return;
    }
    try {
        const response = await fetch(`${serverUrl}/api/clearHistory`, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify({ sessionId: currentSessionId })
        });
        const data = await response.json();
        if (data.success) {
            showStatus('✅ Вся история удалена', 'success');
            loadHistory(); 
        } else {
            showStatus(`❌ Ошибка: ${data.error}`, 'error');
        }
    } catch (error) {
        showStatus(`❌ Ошибка сети: ${error.message}`, 'error');
    }
}
async function calculateDerivative() {
    const select = document.getElementById('derivativeFunctionSelect');
    const selectedIndex = parseInt(select.value);
    if (isNaN(selectedIndex) || !chart.data.datasets[selectedIndex]) {
        showStatus('❌ Выберите функцию для вычисления производной', 'error');
        return;
    }
    const dataset = chart.data.datasets[selectedIndex];
    const originalExpression = dataset.label.replace('y = ', '');
    const xValues = dataset.data.filter(p => p.y !== undefined && p.y !== null)
                               .map(p => p.x);
    if (xValues.length < 2) {
        showStatus('❌ Недостаточно данных для вычисления производной', 'error');
        return;
    }
    const from = Math.min(...xValues);
    const to = Math.max(...xValues);
    const points = Math.min(xValues.length, 500);
    showStatus('⏳ Вычисление производной на сервере...', 'info');
    try {
        const response = await fetch(`${serverUrl}/api/derivative`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                expression: originalExpression,
                from: from,
                to: to,
                points: points,
                h: 1e-5 
            })
        });
        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }
        const data = await response.json();
        if (data.success) {
            const derivativeExpression = data.derivative || `d/dx(${originalExpression})`;
            const color = '#FF5722'; 
            const derivativeLabel = `f'(x) = ${derivativeExpression}`;
            const derivativeIndex = updateChart(data.points, derivativeLabel, color);
            const resultElement = document.getElementById('derivativeResult');
            resultElement.style.display = 'block';
            const derivativeDataset = chart.data.datasets[derivativeIndex];
            const validPoints = derivativeDataset.data.filter(p => p.y !== undefined && p.y !== null);
            if (validPoints.length > 0) {
                const yValues = validPoints.map(p => p.y);
                const maxDeriv = Math.max(...yValues).toFixed(3);
                const minDeriv = Math.min(...yValues).toFixed(3);
                const avgDeriv = (yValues.reduce((a, b) => a + b, 0) / yValues.length).toFixed(3);
                const roots = findRoots(derivativeDataset.data);
                resultElement.innerHTML = `
                    <div><strong>Исходная функция:</strong> f(x) = ${originalExpression}</div>
                    <div><strong>Максимум производной:</strong> ${maxDeriv}</div>
                    <div><strong>Минимум производной:</strong> ${minDeriv}</div>
                    <div><strong>Среднее значение производной:</strong> ${avgDeriv}</div>
                    ${roots.length > 0 ? `<div><strong>Точки экстремума f(x):</strong> x = ${roots.map(r => r.toFixed(3)).join(', ')}</div>` : ''}
                `;
            }
            showStatus(`✅ Производная вычислена и добавлена на график`, 'success');
        } else {
            showStatus(`❌ Ошибка: ${data.error}`, 'error');
        }
    } catch (error) {
        console.error('Ошибка вычисления производной:', error);
        showStatus(`❌ Ошибка: ${error.message}`, 'error');
    }
}
function findRoots(dataset) {
    const roots = [];
    const data = dataset.filter(p => p.y !== undefined && p.y !== null);
    for (let i = 1; i < data.length; i++) {
        const prevY = data[i-1].y;
        const currY = data[i].y;
        if (prevY * currY <= 0 && Math.abs(prevY) < 100 && Math.abs(currY) < 100) {
            const x1 = data[i-1].x;
            const x2 = data[i].x;
            const y1 = prevY;
            const y2 = currY;
            if (y1 !== y2) {
                const root = x1 - y1 * (x2 - x1) / (y2 - y1);
                roots.push(root);
            }
        }
    }
    return roots.slice(0, 10); 
}
async function logout() {
    try {
        if (currentSessionId && currentUsername !== 'Гость') {
            const response = await fetch(`${serverUrl}/api/logout`);
            const data = await response.json();
        }
        currentSessionId = null;
        currentUsername = null;
        localStorage.removeItem('sessionId');
        localStorage.removeItem('username');
        window.location.reload();
    } catch (error) {
        console.error('Ошибка при выходе:', error);
        window.location.reload();
    }
}
function saveAsImage() {
    if (!chart || chart.data.datasets.length === 0) {
        showStatus('Нет графиков для сохранения', 'warning');
        return;
    }
    const timestamp = new Date().toISOString().slice(0,10).replace(/-/g, '');
    const filename = `graph-${timestamp}.png`;
    const link = document.createElement('a');
    link.download = filename;
    link.href = chart.toBase64Image();
    link.click();
    showStatus(`✅ График сохранен как ${filename}`, 'success');
}
