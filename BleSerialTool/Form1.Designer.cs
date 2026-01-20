namespace BleSerialTool
{
    partial class Form1
    {
        /// <summary>
        ///  Required designer variable.
        /// </summary>
        private System.ComponentModel.IContainer components = null;

        /// <summary>
        ///  Clean up any resources being used.
        /// </summary>
        /// <param name="disposing">true if managed resources should be disposed; otherwise, false.</param>
        protected override void Dispose(bool disposing)
        {
            if (disposing && (components != null))
            {
                components.Dispose();
            }
            base.Dispose(disposing);
        }

        #region Windows Form Designer generated code

        /// <summary>
        ///  Required method for Designer support - do not modify
        ///  the contents of this method with the code editor.
        /// </summary>
        private void InitializeComponent()
        {
            this.components = new System.ComponentModel.Container();
            this.mainLayout = new System.Windows.Forms.TableLayoutPanel();
            this.panelTop = new System.Windows.Forms.Panel();
            this.flowLayoutPanelTop = new System.Windows.Forms.FlowLayoutPanel();
            this.lblPort = new System.Windows.Forms.Label();
            this.cbSerialPort = new System.Windows.Forms.ComboBox();
            this.btnRefreshPort = new System.Windows.Forms.Button();
            this.lblBaud = new System.Windows.Forms.Label();
            this.cbBaudRate = new System.Windows.Forms.ComboBox();
            this.btnOpenClose = new System.Windows.Forms.Button();
            this.panelSpacer1 = new System.Windows.Forms.Panel();
            this.btnOneKeyConfig = new System.Windows.Forms.Button();
            this.btnScan = new System.Windows.Forms.Button();
            this.lblMac = new System.Windows.Forms.Label();
            this.txtTargetMac = new System.Windows.Forms.TextBox();
            this.btnConnect = new System.Windows.Forms.Button();
            this.btnDisconnect = new System.Windows.Forms.Button();
            this.splitContainerMiddle = new System.Windows.Forms.SplitContainer();
            this.txtSend = new System.Windows.Forms.TextBox();
            this.panelSendBtn = new System.Windows.Forms.Panel();
            this.btnSend = new System.Windows.Forms.Button();
            this.txtReceive = new System.Windows.Forms.TextBox();
            this.panelReceiveBtn = new System.Windows.Forms.Panel();
            this.chkShowTimestamp = new System.Windows.Forms.CheckBox();
            this.chkSendNewLine = new System.Windows.Forms.CheckBox();
            this.btnClear = new System.Windows.Forms.Button();
            this.statusStrip1 = new System.Windows.Forms.StatusStrip();
            this.lblStatus = new System.Windows.Forms.ToolStripStatusLabel();
            this.serialPort1 = new System.IO.Ports.SerialPort(this.components);

            this.mainLayout.SuspendLayout();
            this.panelTop.SuspendLayout();
            this.flowLayoutPanelTop.SuspendLayout();
            ((System.ComponentModel.ISupportInitialize)(this.splitContainerMiddle)).BeginInit();
            this.splitContainerMiddle.Panel1.SuspendLayout();
            this.splitContainerMiddle.Panel2.SuspendLayout();
            this.splitContainerMiddle.SuspendLayout();
            this.panelSendBtn.SuspendLayout();
            this.panelReceiveBtn.SuspendLayout();
            this.statusStrip1.SuspendLayout();
            this.SuspendLayout();

            // 
            // mainLayout
            // 
            this.mainLayout.ColumnCount = 1;
            this.mainLayout.ColumnStyles.Add(new System.Windows.Forms.ColumnStyle(System.Windows.Forms.SizeType.Percent, 100F));
            this.mainLayout.Controls.Add(this.panelTop, 0, 0);
            this.mainLayout.Controls.Add(this.splitContainerMiddle, 0, 1);
            this.mainLayout.Controls.Add(this.statusStrip1, 0, 2);
            this.mainLayout.Dock = System.Windows.Forms.DockStyle.Fill;
            this.mainLayout.Location = new System.Drawing.Point(0, 0);
            this.mainLayout.Name = "mainLayout";
            this.mainLayout.RowCount = 3;
            this.mainLayout.RowStyles.Add(new System.Windows.Forms.RowStyle(System.Windows.Forms.SizeType.Absolute, 60F));
            this.mainLayout.RowStyles.Add(new System.Windows.Forms.RowStyle(System.Windows.Forms.SizeType.Percent, 100F));
            this.mainLayout.RowStyles.Add(new System.Windows.Forms.RowStyle(System.Windows.Forms.SizeType.Absolute, 25F));
            this.mainLayout.Size = new System.Drawing.Size(800, 600);
            this.mainLayout.TabIndex = 0;

            // 
            // panelTop
            // 
            this.panelTop.Controls.Add(this.flowLayoutPanelTop);
            this.panelTop.Dock = System.Windows.Forms.DockStyle.Fill;
            this.panelTop.Location = new System.Drawing.Point(3, 3);
            this.panelTop.Name = "panelTop";
            this.panelTop.Size = new System.Drawing.Size(794, 54);
            this.panelTop.TabIndex = 0;

            // 
            // flowLayoutPanelTop
            // 
            this.flowLayoutPanelTop.Controls.Add(this.lblPort);
            this.flowLayoutPanelTop.Controls.Add(this.cbSerialPort);
            this.flowLayoutPanelTop.Controls.Add(this.btnRefreshPort);
            this.flowLayoutPanelTop.Controls.Add(this.lblBaud);
            this.flowLayoutPanelTop.Controls.Add(this.cbBaudRate);
            this.flowLayoutPanelTop.Controls.Add(this.btnOpenClose);
            this.flowLayoutPanelTop.Controls.Add(this.panelSpacer1);
            this.flowLayoutPanelTop.Controls.Add(this.btnOneKeyConfig);
            this.flowLayoutPanelTop.Controls.Add(this.btnScan);
            this.flowLayoutPanelTop.Controls.Add(this.lblMac);
            this.flowLayoutPanelTop.Controls.Add(this.txtTargetMac);
            this.flowLayoutPanelTop.Controls.Add(this.btnConnect);
            this.flowLayoutPanelTop.Controls.Add(this.btnDisconnect);
            this.flowLayoutPanelTop.Dock = System.Windows.Forms.DockStyle.Fill;
            this.flowLayoutPanelTop.Location = new System.Drawing.Point(0, 0);
            this.flowLayoutPanelTop.Name = "flowLayoutPanelTop";
            this.flowLayoutPanelTop.Size = new System.Drawing.Size(794, 54);
            this.flowLayoutPanelTop.TabIndex = 0;
            this.flowLayoutPanelTop.Padding = new System.Windows.Forms.Padding(5, 10, 5, 5);

            // 
            // lblPort
            // 
            this.lblPort.AutoSize = true;
            this.lblPort.Location = new System.Drawing.Point(8, 15);
            this.lblPort.Margin = new System.Windows.Forms.Padding(3, 5, 3, 0);
            this.lblPort.Name = "lblPort";
            this.lblPort.Size = new System.Drawing.Size(43, 17);
            this.lblPort.TabIndex = 0;
            this.lblPort.Text = "串口:";

            // 
            // cbSerialPort
            // 
            this.cbSerialPort.DropDownStyle = System.Windows.Forms.ComboBoxStyle.DropDownList;
            this.cbSerialPort.FormattingEnabled = true;
            this.cbSerialPort.Location = new System.Drawing.Point(57, 13);
            this.cbSerialPort.Name = "cbSerialPort";
            this.cbSerialPort.Size = new System.Drawing.Size(80, 25);
            this.cbSerialPort.TabIndex = 1;

            // 
            // btnRefreshPort
            // 
            this.btnRefreshPort.Location = new System.Drawing.Point(143, 13);
            this.btnRefreshPort.Name = "btnRefreshPort";
            this.btnRefreshPort.Size = new System.Drawing.Size(45, 25);
            this.btnRefreshPort.TabIndex = 2;
            this.btnRefreshPort.Text = "刷新";
            this.btnRefreshPort.UseVisualStyleBackColor = true;
            this.btnRefreshPort.Click += new System.EventHandler(this.btnRefreshPort_Click);

            // 
            // lblBaud
            // 
            this.lblBaud.AutoSize = true;
            this.lblBaud.Location = new System.Drawing.Point(194, 15);
            this.lblBaud.Margin = new System.Windows.Forms.Padding(3, 5, 3, 0);
            this.lblBaud.Name = "lblBaud";
            this.lblBaud.Size = new System.Drawing.Size(56, 17);
            this.lblBaud.TabIndex = 3;
            this.lblBaud.Text = "波特率:";

            // 
            // cbBaudRate
            // 
            this.cbBaudRate.DropDownStyle = System.Windows.Forms.ComboBoxStyle.DropDownList;
            this.cbBaudRate.FormattingEnabled = true;
            this.cbBaudRate.Items.AddRange(new object[] {
            "9600",
            "19200",
            "38400",
            "57600",
            "115200",
            "230400",
            "460800"});
            this.cbBaudRate.Location = new System.Drawing.Point(256, 13);
            this.cbBaudRate.Name = "cbBaudRate";
            this.cbBaudRate.Size = new System.Drawing.Size(80, 25);
            this.cbBaudRate.TabIndex = 4;

            // 
            // btnOpenClose
            // 
            this.btnOpenClose.Location = new System.Drawing.Point(342, 13);
            this.btnOpenClose.Name = "btnOpenClose";
            this.btnOpenClose.Size = new System.Drawing.Size(75, 25);
            this.btnOpenClose.TabIndex = 5;
            this.btnOpenClose.Text = "打开串口";
            this.btnOpenClose.UseVisualStyleBackColor = true;
            this.btnOpenClose.Click += new System.EventHandler(this.btnOpenClose_Click);

            // 
            // panelSpacer1
            // 
            this.panelSpacer1.Location = new System.Drawing.Point(423, 13);
            this.panelSpacer1.Name = "panelSpacer1";
            this.panelSpacer1.Size = new System.Drawing.Size(20, 25);
            this.panelSpacer1.TabIndex = 6;

            // 
            // btnOneKeyConfig
            // 
            this.btnOneKeyConfig.Location = new System.Drawing.Point(449, 13);
            this.btnOneKeyConfig.Name = "btnOneKeyConfig";
            this.btnOneKeyConfig.Size = new System.Drawing.Size(75, 25);
            this.btnOneKeyConfig.TabIndex = 7;
            this.btnOneKeyConfig.Text = "一键配置";
            this.btnOneKeyConfig.UseVisualStyleBackColor = true;
            this.btnOneKeyConfig.Click += new System.EventHandler(this.btnOneKeyConfig_Click);

            // 
            // btnScan
            // 
            this.btnScan.Location = new System.Drawing.Point(530, 13);
            this.btnScan.Name = "btnScan";
            this.btnScan.Size = new System.Drawing.Size(75, 25);
            this.btnScan.TabIndex = 8;
            this.btnScan.Text = "扫描设备";
            this.btnScan.UseVisualStyleBackColor = true;
            this.btnScan.Click += new System.EventHandler(this.btnScan_Click);

            // 
            // lblMac
            // 
            this.lblMac.AutoSize = true;
            this.lblMac.Location = new System.Drawing.Point(611, 15);
            this.lblMac.Margin = new System.Windows.Forms.Padding(3, 5, 3, 0);
            this.lblMac.Name = "lblMac";
            this.lblMac.Size = new System.Drawing.Size(41, 17);
            this.lblMac.TabIndex = 9;
            this.lblMac.Text = "MAC:";

            // 
            // txtTargetMac
            // 
            this.txtTargetMac.Location = new System.Drawing.Point(658, 14);
            this.txtTargetMac.Name = "txtTargetMac";
            this.txtTargetMac.Size = new System.Drawing.Size(120, 23);
            this.txtTargetMac.TabIndex = 10;
            this.txtTargetMac.Text = "442C05E63936";

            // 
            // btnConnect
            // 
            this.btnConnect.Location = new System.Drawing.Point(784, 13);
            this.btnConnect.Name = "btnConnect";
            this.btnConnect.Size = new System.Drawing.Size(75, 25);
            this.btnConnect.TabIndex = 11;
            this.btnConnect.Text = "连接设备";
            this.btnConnect.UseVisualStyleBackColor = true;
            this.btnConnect.Click += new System.EventHandler(this.btnConnect_Click);

            // 
            // btnDisconnect
            // 
            this.btnDisconnect.Location = new System.Drawing.Point(865, 13);
            this.btnDisconnect.Name = "btnDisconnect";
            this.btnDisconnect.Size = new System.Drawing.Size(75, 25);
            this.btnDisconnect.TabIndex = 12;
            this.btnDisconnect.Text = "断开连接";
            this.btnDisconnect.UseVisualStyleBackColor = true;
            this.btnDisconnect.Click += new System.EventHandler(this.btnDisconnect_Click);

            // 
            // splitContainerMiddle
            // 
            this.splitContainerMiddle.Dock = System.Windows.Forms.DockStyle.Fill;
            this.splitContainerMiddle.Location = new System.Drawing.Point(3, 63);
            this.splitContainerMiddle.Name = "splitContainerMiddle";
            // 
            // splitContainerMiddle.Panel1
            // 
            this.splitContainerMiddle.Panel1.Controls.Add(this.txtSend);
            this.splitContainerMiddle.Panel1.Controls.Add(this.panelSendBtn);
            // 
            // splitContainerMiddle.Panel2
            // 
            this.splitContainerMiddle.Panel2.Controls.Add(this.txtReceive);
            this.splitContainerMiddle.Panel2.Controls.Add(this.panelReceiveBtn);
            this.splitContainerMiddle.Size = new System.Drawing.Size(794, 509);
            this.splitContainerMiddle.SplitterDistance = 264;
            this.splitContainerMiddle.TabIndex = 1;

            // 
            // txtSend
            // 
            this.txtSend.Dock = System.Windows.Forms.DockStyle.Fill;
            this.txtSend.Location = new System.Drawing.Point(0, 0);
            this.txtSend.Multiline = true;
            this.txtSend.Name = "txtSend";
            this.txtSend.ScrollBars = System.Windows.Forms.ScrollBars.Vertical;
            this.txtSend.Size = new System.Drawing.Size(264, 469);
            this.txtSend.TabIndex = 0;

            // 
            // panelSendBtn
            // 
            this.panelSendBtn.Controls.Add(this.btnSend);
            this.panelSendBtn.Dock = System.Windows.Forms.DockStyle.Bottom;
            this.panelSendBtn.Location = new System.Drawing.Point(0, 469);
            this.panelSendBtn.Name = "panelSendBtn";
            this.panelSendBtn.Size = new System.Drawing.Size(264, 40);
            this.panelSendBtn.TabIndex = 1;

            // 
            // btnSend
            // 
            this.btnSend.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Right)));
            this.btnSend.Location = new System.Drawing.Point(179, 6);
            this.btnSend.Name = "btnSend";
            this.btnSend.Size = new System.Drawing.Size(75, 28);
            this.btnSend.TabIndex = 0;
            this.btnSend.Text = "发送数据";
            this.btnSend.UseVisualStyleBackColor = true;
            this.btnSend.Click += new System.EventHandler(this.btnSend_Click);

            // 
            // txtReceive
            // 
            this.txtReceive.BackColor = System.Drawing.Color.White;
            this.txtReceive.Dock = System.Windows.Forms.DockStyle.Fill;
            this.txtReceive.Font = new System.Drawing.Font("Consolas", 9.75F, System.Drawing.FontStyle.Regular, System.Drawing.GraphicsUnit.Point);
            this.txtReceive.Location = new System.Drawing.Point(0, 0);
            this.txtReceive.Multiline = true;
            this.txtReceive.Name = "txtReceive";
            this.txtReceive.ReadOnly = true;
            this.txtReceive.ScrollBars = System.Windows.Forms.ScrollBars.Vertical;
            this.txtReceive.Size = new System.Drawing.Size(526, 469);
            this.txtReceive.TabIndex = 0;

            // 
            // panelReceiveBtn
            // 
            this.panelReceiveBtn.Controls.Add(this.chkSendNewLine);
            this.panelReceiveBtn.Controls.Add(this.chkShowTimestamp);
            this.panelReceiveBtn.Controls.Add(this.btnClear);
            this.panelReceiveBtn.Dock = System.Windows.Forms.DockStyle.Bottom;
            this.panelReceiveBtn.Location = new System.Drawing.Point(0, 469);
            this.panelReceiveBtn.Name = "panelReceiveBtn";
            this.panelReceiveBtn.Size = new System.Drawing.Size(526, 40);
            this.panelReceiveBtn.TabIndex = 1;

            // 
            // chkShowTimestamp
            // 
            this.chkShowTimestamp.AutoSize = true;
            this.chkShowTimestamp.Location = new System.Drawing.Point(13, 11);
            this.chkShowTimestamp.Name = "chkShowTimestamp";
            this.chkShowTimestamp.Size = new System.Drawing.Size(87, 21);
            this.chkShowTimestamp.TabIndex = 1;
            this.chkShowTimestamp.Text = "显示时间戳";
            this.chkShowTimestamp.UseVisualStyleBackColor = true;

            // 
            // chkSendNewLine
            // 
            this.chkSendNewLine.AutoSize = true;
            this.chkSendNewLine.Location = new System.Drawing.Point(120, 11);
            this.chkSendNewLine.Name = "chkSendNewLine";
            this.chkSendNewLine.Size = new System.Drawing.Size(100, 21);
            this.chkSendNewLine.TabIndex = 2;
            this.chkSendNewLine.Text = "发送新行";
            this.chkSendNewLine.UseVisualStyleBackColor = true;
            this.chkSendNewLine.Checked = true;

            // 
            // btnClear
            // 
            this.btnClear.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Right)));
            this.btnClear.Location = new System.Drawing.Point(441, 6);
            this.btnClear.Name = "btnClear";
            this.btnClear.Size = new System.Drawing.Size(75, 28);
            this.btnClear.TabIndex = 0;
            this.btnClear.Text = "清空显示";
            this.btnClear.UseVisualStyleBackColor = true;
            this.btnClear.Click += new System.EventHandler(this.btnClear_Click);

            // 
            // statusStrip1
            // 
            this.statusStrip1.Items.AddRange(new System.Windows.Forms.ToolStripItem[] {
            this.lblStatus});
            this.statusStrip1.Location = new System.Drawing.Point(0, 578);
            this.statusStrip1.Name = "statusStrip1";
            this.statusStrip1.Size = new System.Drawing.Size(800, 22);
            this.statusStrip1.TabIndex = 2;
            this.statusStrip1.Text = "statusStrip1";

            // 
            // lblStatus
            // 
            this.lblStatus.Name = "lblStatus";
            this.lblStatus.Size = new System.Drawing.Size(44, 17);
            this.lblStatus.Text = "未连接";

            // 
            // Form1
            // 
            this.AutoScaleDimensions = new System.Drawing.SizeF(7F, 17F);
            this.AutoScaleMode = System.Windows.Forms.AutoScaleMode.Font;
            this.ClientSize = new System.Drawing.Size(800, 600);
            this.Controls.Add(this.mainLayout);
            this.Name = "Form1";
            this.Text = "BLE蓝牙适配器调试工具";
            this.Load += new System.EventHandler(this.Form1_Load);
            this.mainLayout.ResumeLayout(false);
            this.mainLayout.PerformLayout();
            this.panelTop.ResumeLayout(false);
            this.flowLayoutPanelTop.ResumeLayout(false);
            this.flowLayoutPanelTop.PerformLayout();
            this.splitContainerMiddle.Panel1.ResumeLayout(false);
            this.splitContainerMiddle.Panel1.PerformLayout();
            this.splitContainerMiddle.Panel2.ResumeLayout(false);
            this.splitContainerMiddle.Panel2.PerformLayout();
            ((System.ComponentModel.ISupportInitialize)(this.splitContainerMiddle)).EndInit();
            this.splitContainerMiddle.ResumeLayout(false);
            this.panelSendBtn.ResumeLayout(false);
            this.panelReceiveBtn.ResumeLayout(false);
            this.panelReceiveBtn.PerformLayout();
            this.statusStrip1.ResumeLayout(false);
            this.statusStrip1.PerformLayout();
            this.ResumeLayout(false);
            this.PerformLayout();

        }

        #endregion

        private System.Windows.Forms.TableLayoutPanel mainLayout;
        private System.Windows.Forms.Panel panelTop;
        private System.Windows.Forms.FlowLayoutPanel flowLayoutPanelTop;
        private System.Windows.Forms.Label lblPort;
        private System.Windows.Forms.ComboBox cbSerialPort;
        private System.Windows.Forms.Button btnRefreshPort;
        private System.Windows.Forms.Label lblBaud;
        private System.Windows.Forms.ComboBox cbBaudRate;
        private System.Windows.Forms.Button btnOpenClose;
        private System.Windows.Forms.Panel panelSpacer1;
        private System.Windows.Forms.Button btnOneKeyConfig;
        private System.Windows.Forms.Button btnScan;
        private System.Windows.Forms.Label lblMac;
        private System.Windows.Forms.TextBox txtTargetMac;
        private System.Windows.Forms.Button btnConnect;
        private System.Windows.Forms.Button btnDisconnect;
        private System.Windows.Forms.SplitContainer splitContainerMiddle;
        private System.Windows.Forms.TextBox txtSend;
        private System.Windows.Forms.Panel panelSendBtn;
        private System.Windows.Forms.Button btnSend;
        private System.Windows.Forms.TextBox txtReceive;
        private System.Windows.Forms.Panel panelReceiveBtn;
        private System.Windows.Forms.Button btnClear;
        private System.Windows.Forms.StatusStrip statusStrip1;
        private System.Windows.Forms.ToolStripStatusLabel lblStatus;
        private System.IO.Ports.SerialPort serialPort1;
        private System.Windows.Forms.CheckBox chkShowTimestamp;
        private System.Windows.Forms.CheckBox chkSendNewLine;
    }
}
