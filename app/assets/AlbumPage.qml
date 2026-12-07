import bb.cascades 1.4

// members: message maps, oldest first; view: the chat page's list (openMedia). The page outlives its list items, so it reads nothing from them.
// ponytail: the page shows the album as it was when opened; reopen it to see a later change.
Page {
    id: page
    property variant view
    property variant members
    // One by one: append() with a whole array might take it as one item.
    onMembersChanged: {
        album.clear()
        for (var i = 0; i < members.length; i++) {
            album.append(members[i])
        }
    }
    titleBar: PageBar {
        title: qsTr("Album")
    }
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ListView {
            id: grid
            function open(msg) {
                page.view.openMedia(msg)
            }
            property string loadingId: page.view ? page.view.mediaLoadingId : ""
            dataModel: ArrayDataModel {
                id: album
            }
            layout: GridListLayout {
                columnCount: 2
                cellAspectRatio: 1
            }
            onTriggered: grid.open(album.data(indexPath))
            listItemComponents: [
                ListItemComponent {
                    AlbumTile {
                        id: cell
                        member: ListItemData
                        loadingId: cell.ListItem.view.loadingId
                    }
                }
            ]
        }
    }
}
