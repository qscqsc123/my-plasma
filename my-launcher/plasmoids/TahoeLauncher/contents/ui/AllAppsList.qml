import QtQuick 2.12
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.0
import org.kde.draganddrop 2.0

ColumnLayout {
	id: allApps
	spacing: 0

	property QtObject allAppsModel: rootModel.modelForRow(0)
	property int categoryIndex: 0
	property QtObject currentModel: allAppsModel
	readonly property bool showingAppOrder: main.showAllApps && currentModel !== null && currentModel === allAppsModel

	property bool showItemsInList: plasmoid.configuration.showAllAppsInList 
	property bool showItemsCategorized: plasmoid.configuration.showAllAppsCategorized

	property Component preferredAppsViewComponent: showItemsCategorized ? applicationsCategorizedViewComponent
		: showItemsInList ? applicationsListViewComponent : applicationsGridViewComponent

	property alias viewItem: appViewLoader.item

	property var appsCategoriesList: { 

		var categories = [];
		var categoryName;
		var categoryIcon;

		for (var i = 0; i < rootModel.count; i++) {
			categoryName  = rootModel.data(rootModel.index(i, 0), Qt.DisplayRole);
			categoryIcon  = rootModel.data(rootModel.index(i, 0), Qt.DecorationRole);
					
			categories.push({
				name: categoryName,
				modelIndex: i,
				icon: categoryIcon
			});
		}
		return categories;
	}

	property var slicedCategories: appsCategoriesList.slice(1)

	function updateShowedModel(index){
		categoryIndex = index;
		currentModel = rootModel.modelForRow(index);
	}

	function reset() {
		allAppsModel = rootModel.modelForRow(0);
		updateShowedModel(categoryIndex < rootModel.count ? categoryIndex : 0);
	}

	Connections {
		target: main

		function onShowAllAppsChanged() {
			// We can't show favorites/recent apps categorized
						// 收藏和最近使用的应用不能按类别显示。
			if(showItemsCategorized) {
				plasmoid.configuration.showAllAppsCategorized = false;
				plasmoid.configuration.showAllAppsInList = true;
			}
		}
	}


	AppCategorySwitcher {
		id: categorySwitcher

		Layout.preferredWidth: parent.width-fs.innerPadding
    	Layout.preferredHeight: visible ? 40 : 0
		model: appsCategoriesList
		visible: !showItemsCategorized && main.showAllApps

		Component.onCompleted: {
			categorySwitcher.categorySwitched.connect(updateShowedModel)
		}
	}

	Loader {
		id: appViewLoader
		
		Layout.fillHeight: true		
		Layout.fillWidth: true
		
		sourceComponent: preferredAppsViewComponent
		active: true
	}

	Component {
		id: applicationsListViewComponent
		AppListView {
			id: appList

			anchors.fill: parent

			showSectionSeparator: false

						triggerModel: main.showAllApps ? currentModel : globalFavorites
			model: ApplicationOrder {
				model: appList.triggerModel
				delegate: appList.applicationDelegate
				useSavedOrder: allApps.showingAppOrder
			}
		}
	}

	Component {
		id: applicationsGridViewComponent

		AppGridView {
			id: grid
			anchors.fill: parent
			anchors.leftMargin: fs.innerPadding / 2
			
						triggerModel: main.showAllApps ? currentModel : globalFavorites
						sortApplications: allApps.showingAppOrder
						reorderFavorites: !main.showAllApps
			canMoveWithKeyboard: true
			//viewItem.highlightFollowsCurrentItem: false
		}
	}

	Component {
		id: applicationsCategorizedViewComponent
		AppsCategorized {
			model: slicedCategories
			anchors.fill: parent
		}
	}

	Connections {
		target: rootModel
		function onRefreshed() { allApps.reset(); }
	}

	Component.onCompleted: reset()
}
