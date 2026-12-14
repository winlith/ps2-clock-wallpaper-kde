import QtQuick
import org.kde.taskmanager as TaskManager
import org.kde.kwindowsystem

Item {
    id: covered

    property rect screenGeometry
    readonly property bool active: _active
    property bool _active: false

    TaskManager.ActivityInfo { id: activityInfo }
    TaskManager.VirtualDesktopInfo { id: desktops }

    TaskManager.TasksModel {
        id: tasks
        groupMode: TaskManager.TasksModel.GroupDisabled
        filterByVirtualDesktop: true
        virtualDesktop: desktops.currentDesktop
        filterByScreen: true
        screenGeometry: covered.screenGeometry
        onDataChanged: covered.recompute()
        onCountChanged: covered.recompute()
    }

    Connections {
        target: KWindowSystem
        function onShowingDesktopChanged() { covered.recompute() }
    }

    Component.onCompleted: recompute()
    onScreenGeometryChanged: recompute()

    function role(index, name) {
        return tasks.data(index, TaskManager.AbstractTasksModel[name]);
    }

    function recompute() {
        let found = false;
        if (!KWindowSystem.showingDesktop) {
            for (let i = 0; i < tasks.count && !found; ++i) {
                const index = tasks.makeModelIndex(i);
                if (role(index, "IsWindow") !== true || role(index, "IsMinimized") === true) continue;
                const activities = role(index, "Activities");
                if (activities && activities.length && activities.indexOf(activityInfo.currentActivity) === -1) continue;
                found = role(index, "IsMaximized") === true || role(index, "IsFullScreen") === true;
            }
        }
        if (found !== _active) _active = found;
    }
}
