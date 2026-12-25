Function JobFilePath()
    Dim shell
    Set shell = CreateObject("WScript.Shell")
    JobFilePath = shell.ExpandEnvironmentStrings("%PUBLIC%") & "\EasyAltiumLib\altium-job.ini"
End Function

Sub WriteJobReadError(message)
    Dim shell, path
    Set shell = CreateObject("WScript.Shell")
    path = shell.ExpandEnvironmentStrings("%PUBLIC%") & "\EasyAltiumLib\job-read-error.ini"
    WriteTextFile path, "Status=ERROR" & vbCrLf & "Message=" & message & vbCrLf
End Sub

Function ReadTextFile(path)
    Dim stream
    Set stream = CreateObject("ADODB.Stream")
    stream.Type = 2
    stream.Charset = "utf-8"
    stream.Open
    stream.LoadFromFile path
    ReadTextFile = stream.ReadText(-1)
    stream.Close
End Function

Sub WriteTextFile(path, text)
    Dim stream
    Set stream = CreateObject("ADODB.Stream")
    stream.Type = 2
    stream.Charset = "utf-8"
    stream.Open
    stream.WriteText text
    stream.SaveToFile path, 2
    stream.Close
End Sub

Sub WriteResult(job, status, message)
    Dim text, details
    details = message
    If job.Exists("Stage") Then details = details & " [Stage: " & job("Stage") & "]"
    text = "Status=" & status & vbCrLf & "Message=" & Replace(details, vbCrLf, " | ") & vbCrLf
    WriteTextFile job("ResultFile"), text
End Sub

Function ReadJob(path)
    Dim job, parts, part, lines, line, pair, key, value, index, pinFields, pin
    Set job = CreateObject("Scripting.Dictionary")
    Set parts = CreateObject("Scripting.Dictionary")
    job.Add "Parts", parts
    Set part = Nothing
    lines = Split(ReadTextFile(path), vbLf)
    For Each line In lines
        line = Replace(line, vbCr, "")
        If line = "[Part]" Then
            Set part = CreateObject("Scripting.Dictionary")
            part("Name") = "Part"
            Set part("Pins") = CreateObject("Scripting.Dictionary")
            parts.Add CStr(parts.Count), part
        ElseIf InStr(line, "=") > 0 Then
            pair = Split(line, "=", 2)
            key = pair(0)
            value = pair(1)
            If part Is Nothing Then
                job(key) = value
            ElseIf key = "Name" Then
                part("Name") = value
            ElseIf key = "Pin" Then
                pinFields = Split(value, vbTab)
                If UBound(pinFields) >= 1 Then
                    Set pin = CreateObject("Scripting.Dictionary")
                    pin("Designator") = pinFields(0)
                    pin("Name") = pinFields(1)
                    If UBound(pinFields) >= 2 Then pin("Electrical") = pinFields(2) Else pin("Electrical") = "0"
                    If UBound(pinFields) >= 3 Then pin("Group") = pinFields(3) Else pin("Group") = ""
                    index = CStr(part("Pins").Count)
                    part("Pins").Add index, pin
                End If
            End If
        End If
    Next
    Set ReadJob = job
End Function

Sub RegroupFromJob()
    On Error Resume Next
    Dim job
    Set job = ReadJob(JobFilePath())
    If Err.Number <> 0 Then
        WriteJobReadError Err.Description
        Err.Clear
        Exit Sub
    End If
    WriteResult job, "RUNNING", "Building multipart schematic library"
    Err.Clear
    RegroupImpl job
    If Err.Number <> 0 Then
        WriteResult job, "ERROR", Err.Description
        Err.Clear
    Else
        WriteResult job, "OK", "Multipart component created: " & job("TargetComponentName")
    End If
End Sub

Sub SyncPcbFromJob()
    On Error Resume Next
    Dim job
    Set job = ReadJob(JobFilePath())
    If Err.Number <> 0 Then
        WriteJobReadError Err.Description
        Err.Clear
        Exit Sub
    End If
    job("Stage") = "Starting shared footprint synchronization"
    WriteResult job, "RUNNING", "Synchronizing shared PCB library"
    Err.Clear
    SyncPcbImpl job
    If Err.Number <> 0 Then
        WriteResult job, "ERROR", Err.Description
        Err.Clear
    Else
        WriteResult job, "OK", "Shared footprint synchronized: " & job("FootprintName")
    End If
End Sub

Sub PlaceFromJob()
    On Error Resume Next
    Dim job
    Set job = ReadJob(JobFilePath())
    If Err.Number <> 0 Then
        WriteJobReadError Err.Description
        Err.Clear
        Exit Sub
    End If
    WriteResult job, "RUNNING", "Placing component"
    Err.Clear
    PlaceImpl job
    If Err.Number <> 0 Then
        WriteResult job, "ERROR", Err.Description
        Err.Clear
    Else
        WriteResult job, "OK", "Component placed: " & job("TargetComponentName")
    End If
End Sub

Function FindComponent(lib, libReference)
    Dim iterator, component
    Set FindComponent = Nothing
    Set iterator = lib.SchLibIterator_Create
    iterator.AddFilter_ObjectSet MkSet(eSchComponent)
    Set component = iterator.FirstSchObject
    Do While Not component Is Nothing
        If StrComp(component.LibReference, libReference, vbTextCompare) = 0 Then
            Set FindComponent = component
            Exit Do
        End If
        Set component = iterator.NextSchObject
    Loop
    lib.SchIterator_Destroy iterator
End Function

Sub RemoveChildObjects(component, objectID)
    Dim iterator, child, guard
    guard = 0
    Do
        Set iterator = component.SchIterator_Create
        iterator.AddFilter_ObjectSet MkSet(objectID)
        Set child = iterator.FirstSchObject
        If child Is Nothing Then
            component.SchIterator_Destroy iterator
            Exit Do
        End If
        component.RemoveSchObject child
        component.SchIterator_Destroy iterator
        guard = guard + 1
        If guard > 10000 Then Exit Do
    Loop
End Sub

Function FootprintMapping(component)
    Dim iterator, model
    FootprintMapping = ""
    Set iterator = component.SchIterator_Create
    iterator.AddFilter_ObjectSet MkSet(eImplementation)
    Set model = iterator.FirstSchObject
    Do While Not model Is Nothing
        If StrComp(model.ModelType, "PCBLIB", vbTextCompare) = 0 Then
            FootprintMapping = model.MapAsString
            Exit Do
        End If
        Set model = iterator.NextSchObject
    Loop
    component.SchIterator_Destroy iterator
End Function

Sub BackupFile(path)
    On Error Resume Next
    Dim fso
    Set fso = CreateObject("Scripting.FileSystemObject")
    If fso.FileExists(path) Then fso.CopyFile path, path & ".before-easyaltiumlib.bak", True
    Err.Clear
End Sub

Sub RegroupImpl(job)
    Dim fso, sourceDoc, outputDoc, sourceLib, outputLib, sourceComp, newComp, oldComp
    Dim mapping, model, parts, partIndex, part, pins, pinIndex, pinData
    Dim templateDoc, templateLib, templateComp, layout
    Dim body, label, pin, leftCount, rightCount, total, height, i, electrical
    Dim bodyWidth, maxNameLength, labelWidth
    job("Stage") = "Checking input files"
    Set fso = CreateObject("Scripting.FileSystemObject")
    If Not fso.FileExists(job("SourceSchLib")) Then Err.Raise 517, , "Source SchLib not found: " & job("SourceSchLib")
    If Not fso.FileExists(job("OutputPcbLib")) Then Err.Raise 517, , "PcbLib not found: " & job("OutputPcbLib")
    If LCase(job("SourceSchLib")) = LCase(job("OutputSchLib")) Then Err.Raise 518, , "Source and output SchLib must be different files"

    Set sourceDoc = Client.OpenDocument("SchLib", job("SourceSchLib"))
    If sourceDoc Is Nothing Then Err.Raise 519, , "Could not open source SchLib"
    Client.ShowDocument sourceDoc
    Set sourceLib = SchServer.GetCurrentSchDocument
    Set sourceComp = FindComponent(sourceLib, job("SourceComponentName"))
    If sourceComp Is Nothing Then Set sourceComp = SchServer.LoadComponentFromLibrary(job("SourceComponentName"), job("SourceSchLib"))
    If sourceComp Is Nothing Then Err.Raise 520, , "Component not found in source SchLib: " & job("SourceComponentName")
    mapping = FootprintMapping(sourceComp)

    If Not fso.FileExists(job("OutputSchLib")) Then fso.CopyFile job("SourceSchLib"), job("OutputSchLib"), False
    BackupFile job("OutputSchLib")
    Set outputDoc = Client.OpenDocument("SchLib", job("OutputSchLib"))
    If outputDoc Is Nothing Then Err.Raise 521, , "Could not open output SchLib"
    Client.ShowDocument outputDoc
    Set outputLib = SchServer.GetCurrentSchDocument
    If outputLib Is Nothing Then Err.Raise 522, , "Output document is not a schematic library"
    If outputLib.ObjectID <> eSchLib Then Err.Raise 522, , "Output document is not a schematic library"

    job("Stage") = "Selecting source or template component"
    Set parts = job("Parts")
    layout = job("Layout")
    If layout = "opamp" Or layout = "transistor_npn" Or layout = "transistor_pnp" Or layout = "mosfet_n" Or layout = "mosfet_p" Or layout = "mosfet_complementary" Then
        If Not fso.FileExists(job("TemplateSchLib")) Then Err.Raise 524, , "Template SchLib not found: " & job("TemplateSchLib")
        Set templateDoc = Client.OpenDocument("SchLib", job("TemplateSchLib"))
        If templateDoc Is Nothing Then Err.Raise 524, , "Could not open template SchLib"
        Client.ShowDocument templateDoc
        Set templateLib = SchServer.GetCurrentSchDocument
        Set templateComp = FindComponent(templateLib, job("TemplateComponentName"))
        If templateComp Is Nothing Then Err.Raise 525, , "Template component not found: " & job("TemplateComponentName")
        job("Stage") = "Replicating template component"
        Set newComp = templateComp.Replicate
        If newComp Is Nothing Then Err.Raise 523, , "Could not replicate template component"
        job("Stage") = "Removing template pins and models"
        RemoveChildObjects newComp, ePin
        RemoveChildObjects newComp, eImplementation
        RemoveChildObjects newComp, eParameter
        job("Stage") = "Copying component parameters"
        CopyParameters sourceComp, newComp
        job("Stage") = "Normalizing template parts"
        NormalizeTemplateParts newComp, templateComp, layout, parts.Count
        job("Stage") = "Showing output library after template normalization"
        Client.ShowDocument outputDoc
        Set outputLib = SchServer.GetCurrentSchDocument
    Else
        Set newComp = sourceComp.Replicate
        If newComp Is Nothing Then Err.Raise 523, , "Could not replicate source component"
        RemoveChildObjects newComp, ePin
        RemoveChildObjects newComp, eRectangle
        RemoveChildObjects newComp, eLine
        RemoveChildObjects newComp, eArc
        RemoveChildObjects newComp, eTextFrame
        RemoveChildObjects newComp, eLabel
        RemoveChildObjects newComp, eEllipse
        RemoveChildObjects newComp, ePolyline
        RemoveChildObjects newComp, ePolygon
        RemoveChildObjects newComp, eImplementation
    End If

    job("Stage") = "Setting component metadata"
    newComp.LibReference = job("TargetComponentName")
    newComp.DesignItemID = job("TargetComponentName")
    newComp.ComponentDescription = sourceComp.ComponentDescription
    newComp.Designator.Text = sourceComp.Designator.Text
    newComp.DisplayMode = 0
    job("Stage") = "Setting component part count"
    newComp.PartCount = parts.Count

    job("Stage") = "Assigning footprint model"
    Set model = newComp.AddSchImplementation
    model.ClearAllDatafileLinks
    model.ModelName = job("FootprintName")
    model.ModelType = "PCBLIB"
    model.Description = "PCB footprint"
    model.MapAsString = mapping
    model.AddDataFileLink job("FootprintName"), job("OutputPcbLib"), "PCBLIB"
    model.IsCurrent = True

    For partIndex = 0 To parts.Count - 1
        Set part = parts(CStr(partIndex))
        newComp.CurrentPartID = partIndex + 1
        Select Case job("Layout")
            Case "single_part"
                DrawRectangularPart newComp, partIndex, part, True
            Case "opamp", "transistor_npn", "transistor_pnp", "mosfet_n", "mosfet_p", "mosfet_complementary"
                job("Stage") = "Adding template pins for part " & CStr(partIndex + 1) & " (" & part("Name") & ")"
                AddTemplatePins newComp, templateComp, partIndex, part, layout
            Case "diode"
                DrawDiode newComp, partIndex, part
            Case Else
                DrawRectangularPart newComp, partIndex, part, False
        End Select
    Next

    job("Stage") = "Saving generated component"
    newComp.CurrentPartID = 1
    Set oldComp = FindComponent(outputLib, job("TargetComponentName"))
    If Not oldComp Is Nothing Then outputLib.RemoveSchComponent oldComp
    outputLib.AddSchComponent newComp
    SchServer.RobotManager.SendMessage Nothing, c_BroadCast, SCHM_PrimitiveRegistration, newComp.I_ObjectAddress
    outputLib.CurrentSchComponent = newComp
    outputLib.GraphicallyInvalidate
    outputDoc.DoFileSave "SchLib"
    InstallLibrary job("OutputPcbLib")
End Sub

Sub CopyParameters(sourceComp, targetComp)
    Dim iterator, parameter
    Set iterator = sourceComp.SchIterator_Create
    iterator.AddFilter_ObjectSet MkSet(eParameter)
    Set parameter = iterator.FirstSchObject
    Do While Not parameter Is Nothing
        targetComp.AddSchObject parameter.Replicate
        Set parameter = iterator.NextSchObject
    Loop
    sourceComp.SchIterator_Destroy iterator
End Sub

Sub RemovePartObjects(component, ownerPartId)
    Dim iterator, child, guard
    guard = 0
    Do
        Set iterator = component.SchIterator_Create
        Set child = iterator.FirstSchObject
        Do While Not child Is Nothing
            If child.OwnerPartId = ownerPartId Then Exit Do
            Set child = iterator.NextSchObject
        Loop
        If child Is Nothing Then
            component.SchIterator_Destroy iterator
            Exit Do
        End If
        component.RemoveSchObject child
        component.SchIterator_Destroy iterator
        guard = guard + 1
        If guard > 10000 Then Exit Do
    Loop
End Sub

Sub RemapPartObjects(component, oldPartId, newPartId)
    Dim iterator, child
    Set iterator = component.SchIterator_Create
    Set child = iterator.FirstSchObject
    Do While Not child Is Nothing
        If child.OwnerPartId = oldPartId Then child.OwnerPartId = newPartId
        Set child = iterator.NextSchObject
    Loop
    component.SchIterator_Destroy iterator
End Sub

Sub DuplicatePartObjects(sourceComp, targetComp, sourcePartId, newPartId)
    Dim iterator, child, clone
    Set iterator = sourceComp.SchIterator_Create
    Set child = iterator.FirstSchObject
    Do While Not child Is Nothing
        If child.OwnerPartId = sourcePartId And child.ObjectID <> ePin And child.ObjectID <> eParameter And child.ObjectID <> eImplementation Then
            Set clone = child.Replicate
            clone.OwnerPartId = newPartId
            clone.OwnerPartDisplayMode = 0
            targetComp.AddSchObject clone
        End If
        Set child = iterator.NextSchObject
    Loop
    sourceComp.SchIterator_Destroy iterator
End Sub

Sub NormalizeTemplateParts(component, templateComp, layout, partCount)
    Dim channelCount, index
    If layout = "opamp" Then
        channelCount = partCount - 1
        If channelCount = 0 Then
            RemovePartObjects component, 2
            RemovePartObjects component, 3
        ElseIf channelCount = 1 Then
            RemovePartObjects component, 2
            RemapPartObjects component, 3, 2
        ElseIf channelCount > 2 Then
            RemapPartObjects component, 3, channelCount + 1
            For index = 3 To channelCount
                DuplicatePartObjects templateComp, component, 1, index
            Next
        End If
    ElseIf layout = "mosfet_p" Then
        RemovePartObjects component, 1
        RemapPartObjects component, 2, 1
    End If
End Sub

Function TemplatePinRole(pin)
    Dim name, designator
    name = UCase(pin.Name)
    designator = UCase(pin.Designator)
    If InStr(name, "IN+") > 0 Or InStr(designator, "IN+") > 0 Then
        TemplatePinRole = "Non-inverting Input"
    ElseIf InStr(name, "IN-") > 0 Or InStr(designator, "IN-") > 0 Then
        TemplatePinRole = "Inverting Input"
    ElseIf InStr(name, "OUT") > 0 Or InStr(designator, "OUT") > 0 Then
        TemplatePinRole = "Output"
    ElseIf InStr(name, "VCC") > 0 Or InStr(name, "VDD") > 0 Or InStr(name, "V+") > 0 Then
        TemplatePinRole = "Positive Supply"
    ElseIf InStr(name, "VEE") > 0 Or InStr(name, "VSS") > 0 Or InStr(name, "GND") > 0 Or InStr(name, "V-") > 0 Then
        TemplatePinRole = "Negative Supply"
    ElseIf name = "B" Or name = "G" Or name = "BASE" Or name = "GATE" Then
        TemplatePinRole = "Base/Gate"
    ElseIf name = "C" Or name = "D" Or name = "COLLECTOR" Or name = "DRAIN" Then
        TemplatePinRole = "Collector/Drain"
    ElseIf name = "E" Or name = "S" Or name = "EMITTER" Or name = "SOURCE" Then
        TemplatePinRole = "Emitter/Source"
    Else
        TemplatePinRole = "Other"
    End If
End Function

Function FindTemplatePin(templateComp, templatePartId, role)
    Dim iterator, pin
    Set FindTemplatePin = Nothing
    Set iterator = templateComp.SchIterator_Create
    iterator.AddFilter_ObjectSet MkSet(ePin)
    Set pin = iterator.FirstSchObject
    Do While Not pin Is Nothing
        If pin.OwnerPartId = templatePartId Then
            If TemplatePinRole(pin) = role Then
                Set FindTemplatePin = pin
                Exit Do
            End If
        End If
        Set pin = iterator.NextSchObject
    Loop
    templateComp.SchIterator_Destroy iterator
End Function

Sub AddPinFromTemplate(component, partIndex, templatePin, pinData)
    Dim pin
    Set pin = templatePin.Replicate
    pin.Designator = pinData("Designator")
    pin.Name = pinData("Name")
    pin.Electrical = eElectricPassive
    pin.ShowName = True
    pin.ShowDesignator = True
    pin.OwnerPartId = partIndex + 1
    pin.OwnerPartDisplayMode = 0
    component.AddSchObject pin
End Sub

Sub AddTemplatePins(component, templateComp, partIndex, part, layout)
    Dim pins, pinData, pinIndex, templatePartId, templatePin, role
    Set pins = part("Pins")
    For pinIndex = 0 To pins.Count - 1
        Set pinData = pins(CStr(pinIndex))
        role = pinData("Group")
        templatePartId = partIndex + 1
        If layout = "opamp" And part("Name") = "Power" Then templatePartId = 3
        If layout = "opamp" And templatePartId > 2 Then templatePartId = 1
        If layout = "mosfet_p" Then templatePartId = 2
        Set templatePin = FindTemplatePin(templateComp, templatePartId, role)
        If templatePin Is Nothing And layout = "opamp" And templatePartId <> 1 Then Set templatePin = FindTemplatePin(templateComp, 1, role)
        If templatePin Is Nothing Then
            AddPinAt component, partIndex, pinData, -200, 200 + pinIndex * 100, eRotate180
        Else
            AddPinFromTemplate component, partIndex, templatePin, pinData
        End If
    Next
End Sub

Sub AddText(component, partIndex, text, x, y, fontSize)
    Dim label
    Set label = SchServer.SchObjectFactory(eLabel, eCreate_Default)
    label.Text = text
    label.Location = Point(MilsToCoord(x), MilsToCoord(y))
    label.FontID = SchServer.FontManager.GetFontID(fontSize, 0, False, False, False, False, "Times New Roman")
    label.Color = RGB(128, 0, 0)
    label.OwnerPartId = partIndex + 1
    label.OwnerPartDisplayMode = 0
    component.AddSchObject label
End Sub

Sub AddPinAt(component, partIndex, pinData, x, y, orientation)
    Dim pin
    Set pin = SchServer.SchObjectFactory(ePin, eCreate_Default)
    pin.PinLength = MilsToCoord(100)
    pin.Designator = pinData("Designator")
    pin.Name = pinData("Name")
    pin.Electrical = eElectricPassive
    pin.ShowName = True
    pin.ShowDesignator = True
    pin.OwnerPartId = partIndex + 1
    pin.OwnerPartDisplayMode = 0
    pin.Location = Point(MilsToCoord(x), MilsToCoord(y))
    pin.Orientation = orientation
    component.AddSchObject pin
End Sub

Sub AddLinePrimitive(component, partIndex, x1, y1, x2, y2)
    AddLinePrimitiveColor component, partIndex, x1, y1, x2, y2, RGB(128, 0, 0)
End Sub

Sub AddLinePrimitiveColor(component, partIndex, x1, y1, x2, y2, color)
    Dim line
    Set line = SchServer.SchObjectFactory(eLine, eCreate_Default)
    line.Location = Point(MilsToCoord(x1), MilsToCoord(y1))
    line.Corner = Point(MilsToCoord(x2), MilsToCoord(y2))
    line.LineWidth = eSmall
    line.Color = color
    line.OwnerPartId = partIndex + 1
    line.OwnerPartDisplayMode = 0
    component.AddSchObject line
End Sub

Sub AddTrianglePrimitive(component, partIndex, x1, y1, x2, y2, x3, y3, filled)
    AddTrianglePrimitiveColor component, partIndex, x1, y1, x2, y2, x3, y3, filled, RGB(128, 0, 0)
End Sub

Sub AddTrianglePrimitiveColor(component, partIndex, x1, y1, x2, y2, x3, y3, filled, color)
    Dim polygon
    Set polygon = SchServer.SchObjectFactory(ePolygon, eCreate_Default)
    polygon.VerticesCount = 4
    polygon.Vertex(1) = Point(MilsToCoord(x1), MilsToCoord(y1))
    polygon.Vertex(2) = Point(MilsToCoord(x2), MilsToCoord(y2))
    polygon.Vertex(3) = Point(MilsToCoord(x3), MilsToCoord(y3))
    polygon.Vertex(4) = Point(MilsToCoord(x1), MilsToCoord(y1))
    polygon.LineWidth = eSmall
    polygon.Color = color
    polygon.AreaColor = RGB(255, 255, 176)
    polygon.IsSolid = filled
    polygon.OwnerPartId = partIndex + 1
    polygon.OwnerPartDisplayMode = 0
    component.AddSchObject polygon
End Sub

Sub AddCirclePrimitive(component, partIndex, x, y, radius)
    Dim circle
    Set circle = SchServer.SchObjectFactory(eArc, eCreate_Default)
    circle.Location = Point(MilsToCoord(x), MilsToCoord(y))
    circle.Radius = MilsToCoord(radius)
    circle.StartAngle = 0
    circle.EndAngle = 360
    circle.LineWidth = eSmall
    circle.Color = RGB(128, 0, 0)
    circle.OwnerPartId = partIndex + 1
    circle.OwnerPartDisplayMode = 0
    component.AddSchObject circle
End Sub

Sub DrawRectangularPart(component, partIndex, part, spaced)
    Dim pins, pinData, body, total, height, bodyWidth, maxNameLength, labelWidth
    Dim groupCount, lastGroup, y, pinIndex
    Set pins = part("Pins")
    total = pins.Count
    maxNameLength = 0
    groupCount = 0
    lastGroup = ""
    For pinIndex = 0 To total - 1
        Set pinData = pins(CStr(pinIndex))
        If Len(pinData("Name")) > maxNameLength Then maxNameLength = Len(pinData("Name"))
        If spaced And pinData("Group") <> lastGroup And pinData("Group") <> "" Then
            groupCount = groupCount + 1
            lastGroup = pinData("Group")
        End If
    Next
    If spaced Then
        height = total * 100 + groupCount * 150 + 350
    Else
        height = (total + 3) * 100
    End If
    If height < 500 Then height = 500
    bodyWidth = 500 + maxNameLength * 50
    If bodyWidth < 900 Then bodyWidth = 900
    labelWidth = 300 + Len(part("Name")) * 70
    If labelWidth > bodyWidth Then bodyWidth = labelWidth

    Set body = SchServer.SchObjectFactory(eRectangle, eCreate_Default)
    body.Location = Point(MilsToCoord(0), MilsToCoord(0))
    body.Corner = Point(MilsToCoord(bodyWidth), MilsToCoord(height))
    body.LineWidth = eSmall
    body.Color = RGB(128, 0, 0)
    body.AreaColor = RGB(255, 255, 176)
    body.IsSolid = True
    body.OwnerPartId = partIndex + 1
    body.OwnerPartDisplayMode = 0
    component.AddSchObject body
    AddText component, partIndex, part("Name"), 40, height - 150, 8

    If spaced Then y = height - 300 Else y = height - 250
    lastGroup = ""
    For pinIndex = 0 To total - 1
        Set pinData = pins(CStr(pinIndex))
        If spaced And pinData("Group") <> lastGroup And pinData("Group") <> "" Then
            If pinIndex > 0 Then y = y - 75
            AddText component, partIndex, pinData("Group"), 40, y, 6
            y = y - 125
            lastGroup = pinData("Group")
        End If
        AddPinAt component, partIndex, pinData, 0, y, eRotate180
        y = y - 100
    Next
End Sub

Sub DrawOpamp(component, partIndex, part)
    Dim pins, pinData, pinIndex, role, otherIndex
    Set pins = part("Pins")
    AddTrianglePrimitive component, partIndex, 0, 0, 0, 600, 800, 300, True
    AddText component, partIndex, part("Name"), 80, 700, 8
    AddText component, partIndex, "+", 60, 180, 10
    AddText component, partIndex, "-", 60, 380, 10
    AddLinePrimitive component, partIndex, -100, 200, 0, 200
    AddLinePrimitive component, partIndex, -100, 400, 0, 400
    AddLinePrimitive component, partIndex, 800, 300, 900, 300
    AddLinePrimitive component, partIndex, 400, 600, 400, 700
    AddLinePrimitive component, partIndex, 400, 0, 400, -100
    otherIndex = 0
    For pinIndex = 0 To pins.Count - 1
        Set pinData = pins(CStr(pinIndex))
        role = pinData("Group")
        Select Case role
            Case "Non-inverting Input"
                AddPinAt component, partIndex, pinData, -200, 200, eRotate180
            Case "Inverting Input"
                AddPinAt component, partIndex, pinData, -200, 400, eRotate180
            Case "Output"
                AddPinAt component, partIndex, pinData, 1000, 300, eRotate0
            Case "Positive Supply"
                AddPinAt component, partIndex, pinData, 400, 800, eRotate90
            Case "Negative Supply"
                AddPinAt component, partIndex, pinData, 400, -200, eRotate270
            Case Else
                AddPinAt component, partIndex, pinData, -200, 500 + otherIndex * 100, eRotate180
                otherIndex = otherIndex + 1
        End Select
    Next
End Sub

Sub DrawTransistor(component, partIndex, part, layout)
    Dim pins, pinData, pinIndex, role, otherIndex
    Set pins = part("Pins")
    otherIndex = 0
    If layout = "mosfet_n" Or layout = "mosfet_p" Then
        AddLinePrimitive component, partIndex, 200, 100, 200, 500
        AddLinePrimitive component, partIndex, 100, 300, 200, 300
        AddLinePrimitive component, partIndex, 320, 150, 320, 250
        AddLinePrimitive component, partIndex, 320, 350, 320, 450
        AddLinePrimitive component, partIndex, 320, 300, 320, 300
        AddLinePrimitive component, partIndex, 320, 500, 700, 500
        AddLinePrimitive component, partIndex, 320, 100, 700, 100
        AddLinePrimitive component, partIndex, -100, 300, 100, 300
        AddLinePrimitive component, partIndex, 400, 200, 400, 400
        AddTrianglePrimitive component, partIndex, 390, 250, 390, 350, 500, 300, True
        AddText component, partIndex, part("Name"), 100, 650, 8
    Else
        AddCirclePrimitive component, partIndex, 300, 300, 300
        AddLinePrimitive component, partIndex, 250, 100, 250, 500
        AddLinePrimitive component, partIndex, 100, 300, 250, 300
        AddLinePrimitive component, partIndex, 250, 400, 700, 600
        AddLinePrimitive component, partIndex, 250, 200, 700, 0
        AddLinePrimitive component, partIndex, -100, 300, 100, 300
        If layout = "transistor_npn" Then
            AddTrianglePrimitive component, partIndex, 470, 150, 470, 90, 540, 60, True
        Else
            AddTrianglePrimitive component, partIndex, 300, 240, 300, 180, 360, 210, True
        End If
        AddText component, partIndex, part("Name"), 100, 650, 8
    End If
    For pinIndex = 0 To pins.Count - 1
        Set pinData = pins(CStr(pinIndex))
        role = pinData("Group")
        If role = "Other" And pins.Count = 3 Then
            If pinIndex = 0 Then role = "Base/Gate"
            If pinIndex = 1 Then role = "Collector/Drain"
            If pinIndex = 2 Then role = "Emitter/Source"
        End If
        Select Case role
            Case "Base/Gate"
                AddPinAt component, partIndex, pinData, -200, 300, eRotate180
            Case "Collector/Drain"
                If layout = "mosfet_n" Or layout = "mosfet_p" Then
                    AddPinAt component, partIndex, pinData, 800, 500, eRotate0
                Else
                    AddPinAt component, partIndex, pinData, 800, 600, eRotate0
                End If
            Case "Emitter/Source"
                If layout = "mosfet_n" Or layout = "mosfet_p" Then
                    AddPinAt component, partIndex, pinData, 800, 100, eRotate0
                Else
                    AddPinAt component, partIndex, pinData, 800, 0, eRotate0
                End If
            Case Else
                AddPinAt component, partIndex, pinData, 400, 300 + otherIndex * 100, eRotate0
                otherIndex = otherIndex + 1
        End Select
    Next
End Sub

Sub DrawDiode(component, partIndex, part)
    Dim pins, pinData, pinIndex, role, otherIndex
    Set pins = part("Pins")
    AddLinePrimitiveColor component, partIndex, -100, 300, 200, 300, RGB(0, 0, 128)
    AddLinePrimitiveColor component, partIndex, 450, 300, 700, 300, RGB(0, 0, 128)
    AddTrianglePrimitiveColor component, partIndex, 200, 150, 200, 450, 450, 300, False, RGB(0, 0, 128)
    AddLinePrimitiveColor component, partIndex, 450, 150, 450, 450, RGB(0, 0, 128)
    otherIndex = 0
    For pinIndex = 0 To pins.Count - 1
        Set pinData = pins(CStr(pinIndex))
        role = pinData("Group")
        If role = "Other" And pins.Count = 2 Then
            If pinIndex = 0 Then role = "Anode"
            If pinIndex = 1 Then role = "Cathode"
        End If
        Select Case role
            Case "Anode"
                AddPinAt component, partIndex, pinData, -200, 300, eRotate180
            Case "Cathode"
                AddPinAt component, partIndex, pinData, 800, 300, eRotate0
            Case Else
                AddPinAt component, partIndex, pinData, -200, 500 + otherIndex * 100, eRotate180
                otherIndex = otherIndex + 1
        End Select
    Next
End Sub

Sub InstallLibrary(path)
    Dim i, count
    On Error Resume Next
    count = IntegratedLibraryManager.InstalledLibraryCount
    For i = 0 To count - 1
        If LCase(IntegratedLibraryManager.InstalledLibraryPath(i)) = LCase(path) Then Exit Sub
    Next
    IntegratedLibraryManager.InstallLibrary path
    Err.Clear
    On Error GoTo 0
End Sub

Function FindPcbComponent(lib, componentName)
    Dim iterator, component
    Set FindPcbComponent = Nothing
    Set iterator = lib.LibraryIterator_Create
    Set component = iterator.FirstPCBObject
    Do While Not component Is Nothing
        If StrComp(component.Name, componentName, vbTextCompare) = 0 Then
            Set FindPcbComponent = component
            Exit Do
        End If
        Set component = iterator.NextPCBObject
    Loop
    lib.LibraryIterator_Destroy iterator
End Function

Sub SyncPcbImpl(job)
    Dim sourceDoc, outputDoc, sourceLib, outputLib, sourceComp, newComp, oldComp
    job("Stage") = "Opening source PCB library"
    Set sourceDoc = Client.OpenDocument("PcbLib", job("SourcePcbLib"))
    If sourceDoc Is Nothing Then Err.Raise 540, , "Could not open source PcbLib: " & job("SourcePcbLib")
    Client.ShowDocument sourceDoc
    Set sourceLib = PCBServer.GetCurrentPCBLibrary
    Set sourceComp = FindPcbComponent(sourceLib, job("SourceFootprintName"))
    If sourceComp Is Nothing Then Err.Raise 541, , "Source footprint not found: " & job("SourceFootprintName")

    job("Stage") = "Backing up shared PCB library"
    BackupFile job("OutputPcbLib")
    Set outputDoc = Client.OpenDocument("PcbLib", job("OutputPcbLib"))
    If outputDoc Is Nothing Then Err.Raise 542, , "Could not open shared PcbLib: " & job("OutputPcbLib")
    Client.ShowDocument outputDoc
    Set outputLib = PCBServer.GetCurrentPCBLibrary
    If outputLib Is Nothing Then Err.Raise 543, , "Output document is not a PCB library"

    job("Stage") = "Copying footprint and 3D model"
    Set oldComp = FindPcbComponent(outputLib, job("FootprintName"))
    If Not oldComp Is Nothing Then outputLib.RemoveComponent oldComp
    Set newComp = outputLib.CreateNewComponent
    If newComp Is Nothing Then Err.Raise 544, , "Could not create shared footprint"
    newComp.Name = job("FootprintName")
    sourceComp.CopyTo newComp, 0
    outputLib.CurrentComponent = newComp
    outputDoc.DoFileSave "PcbLib"
    InstallLibrary job("OutputPcbLib")
End Sub

Sub PlaceImpl(job)
    Dim sheet, document, component, fileName, newDocument
    If SchServer Is Nothing Then Err.Raise 530, , "Schematic server is unavailable"
    If job.Exists("CreateNewSheet") And job("CreateNewSheet") = "1" Then
        Set newDocument = CreateNewDocumentFromDocumentKind("SCH")
        If newDocument Is Nothing Then Err.Raise 533, , "Could not create a schematic document"
    End If
    Set sheet = SchServer.GetCurrentSchDocument
    If sheet Is Nothing Then Err.Raise 531, , "Open a schematic document before placing a component"
    fileName = sheet.GetState_DocumentName
    If UCase(Right(fileName, 7)) <> ".SCHDOC" Then Err.Raise 531, , "The active document is not a schematic"
    InstallLibrary job("OutputPcbLib")
    InstallLibrary job("SourceSchLib")
    Set component = SchServer.LoadComponentFromLibrary(job("TargetComponentName"), job("SourceSchLib"))
    If component Is Nothing Then Err.Raise 532, , "Could not load component: " & job("TargetComponentName")
    sheet.AddSchObject component
    component.MoveToXY 0, 0
    component.SetState_Orientation 0
    sheet.GraphicallyInvalidate
    Set document = Client.OpenDocument("SCH", fileName)
    If Not document Is Nothing Then Client.ShowDocument document
End Sub
